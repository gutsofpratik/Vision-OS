#include "appinstall.h"
#include "archivebrowse.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <unistd.h>

namespace AppInstall {
namespace {

constexpr qint64 kMaxEntryBytes = qint64(2) * 1024 * 1024 * 1024;
constexpr qint64 kMaxBundleBytes = qint64(4) * 1024 * 1024 * 1024;

QString cleanAbs(const QString& p) {
    QString out = QDir::cleanPath(QFileInfo(p).absoluteFilePath());
    while (out.size() > 1 && out.endsWith(QLatin1Char('/')))
        out.chop(1);
    return out;
}

bool hasElfMagic(const QByteArray& head) {
    return head.size() >= 4 && head.at(0) == '\x7f'
        && head.at(1) == 'E' && head.at(2) == 'L'
        && head.at(3) == 'F';
}

bool fileIsElf(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        && hasElfMagic(f.read(4));
}

// Control characters (a newline above all) never survive
// into a display name: the name lands in the registered
// .desktop entry's Name= line and in the installed file
// name, so a crafted "Zap\nExec=evil.AppImage" would
// otherwise smuggle a second Exec line into the entry
// (security batch1170).
QString stripControls(const QString& in) {
    QString out;
    out.reserve(in.size());
    for (const QChar ch : in)
        out += (ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            ? QLatin1Char(' ') : ch;
    return out;
}

// "Foo-1.2.3-x86_64.AppImage" -> "Foo"; "Foo_Bar" -> "Foo Bar".
QString displayName(const QString& fileName) {
    QString stem = stripControls(
        QFileInfo(fileName).completeBaseName());
    static const QRegularExpression kTail(
        QStringLiteral("[-_](x86_64|amd64|aarch64|arm64|linux|"
                       "appimage|v?\\d+(\\.\\d+)*)$"),
        QRegularExpression::CaseInsensitiveOption);
    QString prev;
    while (prev != stem) {
        prev = stem;
        stem.remove(kTail);
    }
    stem.replace(QLatin1Char('_'), QLatin1Char(' '));
    stem = stem.trimmed();
    return stem.isEmpty()
        ? stripControls(QFileInfo(fileName).completeBaseName())
              .trimmed()
        : stem;
}

QString slug(const QString& name) {
    QString s = name.toLower();
    s.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")),
              QStringLiteral("-"));
    while (s.startsWith(QLatin1Char('-'))) s.remove(0, 1);
    while (s.endsWith(QLatin1Char('-'))) s.chop(1);
    return s.isEmpty() ? QStringLiteral("app") : s;
}

bool isAppImageName(const QString& name) {
    return name.endsWith(QStringLiteral(".appimage"),
                         Qt::CaseInsensitive);
}
bool isAppDirName(const QString& name) {
    return name.endsWith(QStringLiteral(".app"),
                         Qt::CaseInsensitive);
}

// Bundle-relative executable/icon inside a real .app folder.
// Returns "" execRel when the bundle carries no Linux
// executable; sets *machOOnly when Contents/MacOS exists
// but nothing in it is ELF (a real macOS app).
QString bundleExecRel(const QString& bundle,
                      const QString& stem, bool* machOOnly) {
    *machOOnly = false;
    if (fileIsElf(QDir(bundle).filePath(QStringLiteral("AppRun"))))
        return QStringLiteral("AppRun");
    if (fileIsElf(QDir(bundle).filePath(stem)))
        return stem;
    const QDir macos(QDir(bundle).filePath(
        QStringLiteral("Contents/MacOS")));
    if (macos.exists()) {
        const QStringList files = macos.entryList(
            QDir::Files | QDir::NoDotAndDotDot);
        // The bundle-named executable first (macOS grammar),
        // then any other ELF in Contents/MacOS.
        QStringList ordered = files;
        ordered.removeAll(stem);
        ordered.prepend(stem);
        for (const QString& f : ordered)
            if (files.contains(f)
                && fileIsElf(macos.filePath(f)))
                return QStringLiteral("Contents/MacOS/") + f;
        if (!files.isEmpty()) *machOOnly = true;
    }
    return {};
}

QString bundleIconRel(const QString& bundle,
                      const QString& stem) {
    const auto pick = [](const QDir& dir,
                         const QString& prefix) -> QString {
        if (!dir.exists()) return {};
        QStringList imgs;
        for (const QString& f : dir.entryList(
                 QDir::Files | QDir::NoDotAndDotDot)) {
            const QString lower = f.toLower();
            if (lower.endsWith(QStringLiteral(".png"))
                || lower.endsWith(QStringLiteral(".svg")))
                imgs.append(f);
        }
        if (imgs.isEmpty()) return {};
        std::sort(imgs.begin(), imgs.end());
        return prefix + imgs.first();
    };
    QString icon = pick(QDir(QDir(bundle).filePath(
                            QStringLiteral("Contents/Resources"))),
                        QStringLiteral("Contents/Resources/"));
    if (icon.isEmpty())
        icon = pick(QDir(bundle), QString());
    Q_UNUSED(stem);
    return icon;
}

Candidate inspectAppDir(const QString& path) {
    Candidate c;
    c.sourcePath = path;
    const QFileInfo fi(path);
    const QString stem = fi.completeBaseName();
    bool machOOnly = false;
    const QString execRel =
        bundleExecRel(path, stem, &machOOnly);
    if (execRel.isEmpty()) {
        if (machOOnly)
            c.error = QStringLiteral(
                "%1 is a macOS app with no Linux executable; "
                "it cannot be installed to run here.")
                          .arg(fi.fileName());
        return c;
    }
    c.ok = true;
    c.kind = QStringLiteral("appdir");
    c.appName = displayName(fi.fileName());
    c.execRel = execRel;
    c.iconRel = bundleIconRel(path, stem);
    return c;
}

Candidate inspectArchive(const QString& path) {
    Candidate c;
    c.sourcePath = path;
    if (!ArchiveBrowse::isArchiveName(QFileInfo(path).fileName()))
        return c;
    const ArchiveBrowse::Listing listing =
        ArchiveBrowse::listArchive(path);
    if (!listing.ok || listing.truncated) return c;

    // Distinct top-level (or one-wrapper-deep) app roots.
    struct Root { QString inner; bool appDir; };
    QList<Root> roots;
    const auto addRoot = [&roots](const QString& inner,
                                  bool appDir) {
        for (const Root& r : roots)
            if (r.inner == inner) return;
        roots.append({inner, appDir});
    };
    for (const ArchiveBrowse::Entry& e : listing.entries) {
        const QStringList parts =
            e.path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        for (int depth = 1; depth <= 2 && depth <= parts.size();
             ++depth) {
            const QString name = parts.at(depth - 1);
            const QString inner =
                parts.mid(0, depth).join(QLatin1Char('/'));
            if (isAppDirName(name)
                && (e.isDir || parts.size() > depth))
                addRoot(inner, true);
            else if (isAppImageName(name) && !e.isDir
                     && parts.size() == depth)
                addRoot(inner, false);
        }
    }
    if (roots.size() != 1) return c; // none, or ambiguous
    const Root root = roots.first();
    const QString rootName =
        QFileInfo(root.inner).fileName();

    if (!root.appDir) {
        // Verify the payload really is ELF before offering
        // the sheet (head only; nothing is executed).
        for (const ArchiveBrowse::Entry& e : listing.entries) {
            if (e.path != root.inner) continue;
            const ArchiveBrowse::Extracted head =
                ArchiveBrowse::extractEntry(path, e, 64);
            if (!head.ok || !hasElfMagic(head.data)) return c;
            break;
        }
        c.ok = true;
        c.kind = QStringLiteral("archive-appimage");
        c.innerPath = root.inner;
        c.appName = displayName(rootName);
        return c;
    }

    // .app inside the archive: find its executable and icon
    // from the listing, ELF-checking the executable head.
    const QString stem = QFileInfo(rootName).completeBaseName();
    const QString prefix = root.inner + QLatin1Char('/');
    QStringList execTries = {
        prefix + QStringLiteral("AppRun"), prefix + stem};
    QString iconRel;
    for (const ArchiveBrowse::Entry& e : listing.entries) {
        if (!e.path.startsWith(prefix) || e.isDir) continue;
        const QString rel = e.path.mid(prefix.size());
        if (rel.startsWith(QStringLiteral("Contents/MacOS/"))
            && !rel.mid(15).contains(QLatin1Char('/')))
            execTries.append(e.path);
        const QString lower = rel.toLower();
        if (iconRel.isEmpty()
            && (lower.startsWith(
                    QStringLiteral("contents/resources/"))
                || !rel.contains(QLatin1Char('/')))
            && (lower.endsWith(QStringLiteral(".png"))
                || lower.endsWith(QStringLiteral(".svg"))))
            iconRel = rel;
    }
    for (const QString& tryPath : execTries) {
        for (const ArchiveBrowse::Entry& e : listing.entries) {
            if (e.path != tryPath || e.isDir) continue;
            const ArchiveBrowse::Extracted head =
                ArchiveBrowse::extractEntry(path, e, 64);
            if (head.ok && hasElfMagic(head.data)) {
                c.ok = true;
                c.kind = QStringLiteral("archive-appdir");
                c.innerPath = root.inner;
                c.appName = displayName(rootName);
                c.execRel = tryPath.mid(prefix.size());
                c.iconRel = iconRel;
                return c;
            }
        }
    }
    return c;
}

bool copyTree(const QString& src, const QString& dst,
              QString* error) {
    const QFileInfo fi(src);
    if (fi.isSymLink()) {
        const QString target = fi.symLinkTarget();
        // Preserve the link as stored where possible: a
        // relative target stays relative.
        const QByteArray raw =
            QFile::encodeName(src);
        char buf[4096];
        const ssize_t n =
            ::readlink(raw.constData(), buf, sizeof(buf) - 1);
        const QString stored =
            n > 0 ? QString::fromUtf8(buf, int(n)) : target;
        if (!QFile::link(stored, dst)) {
            *error = QStringLiteral("Could not copy %1.")
                         .arg(fi.fileName());
            return false;
        }
        return true;
    }
    if (fi.isDir()) {
        if (!QDir().mkpath(dst)) {
            *error = QStringLiteral("Could not create %1.")
                         .arg(dst);
            return false;
        }
        const QFileInfoList kids = QDir(src).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot
            | QDir::Hidden | QDir::System);
        for (const QFileInfo& k : kids)
            if (!copyTree(k.absoluteFilePath(),
                          QDir(dst).filePath(k.fileName()),
                          error))
                return false;
        QFile::setPermissions(dst, fi.permissions());
        return true;
    }
    if (!fi.isFile() || !QFile::copy(src, dst)) {
        *error = QStringLiteral("Could not copy %1.")
                     .arg(fi.fileName());
        return false;
    }
    QFile::setPermissions(dst, fi.permissions());
    return true;
}

void removeTreeQuiet(const QString& path) {
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink())
        QDir(path).removeRecursively();
    else
        QFile::remove(path);
}

bool writeEntryBytes(const QString& archive,
                     const ArchiveBrowse::Entry& e,
                     const QString& dst, QString* error) {
    if (e.size > kMaxEntryBytes) {
        *error = QStringLiteral(
                     "%1 is too large to install from an "
                     "archive here.")
                     .arg(QFileInfo(e.path).fileName());
        return false;
    }
    const ArchiveBrowse::Extracted got =
        ArchiveBrowse::extractEntry(archive, e,
                                    e.size > 0 ? e.size : 1);
    if (!got.ok || got.truncated) {
        *error = got.error.isEmpty()
            ? QStringLiteral("Could not read %1 from the "
                             "archive.")
                  .arg(QFileInfo(e.path).fileName())
            : got.error;
        return false;
    }
    if (!QDir().mkpath(QFileInfo(dst).absolutePath())) {
        *error = QStringLiteral("Could not create %1.")
                     .arg(QFileInfo(dst).absolutePath());
        return false;
    }
    QFile f(dst);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(got.data) != got.data.size()) {
        *error = QStringLiteral("Could not write %1.").arg(dst);
        return false;
    }
    f.close();
    // Archive mode bits, minus setuid/setgid/sticky.
    const int mode = e.mode & 0777;
    if (mode != 0) {
        QFileDevice::Permissions perms;
        if (mode & 0400) perms |= QFileDevice::ReadOwner;
        if (mode & 0200) perms |= QFileDevice::WriteOwner;
        if (mode & 0100) perms |= QFileDevice::ExeOwner;
        if (mode & 0040) perms |= QFileDevice::ReadGroup;
        if (mode & 0010) perms |= QFileDevice::ExeGroup;
        if (mode & 0004) perms |= QFileDevice::ReadOther;
        if (mode & 0001) perms |= QFileDevice::ExeOther;
        QFile::setPermissions(dst, perms);
    }
    return true;
}

QString execQuote(const QString& path) {
    // Char by char: a newline/CR/tab in the path (a home or
    // Applications folder name can carry one) must reach the
    // entry as the desktop-entry escape, never as a literal
    // line break that starts a smuggled key (batch1170).
    QString q;
    for (const QChar ch : path) {
        if (ch == QLatin1Char('\\')) q += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('"')) q += QStringLiteral("\\\"");
        else if (ch == QLatin1Char('$')) q += QStringLiteral("\\$");
        else if (ch == QLatin1Char('`')) q += QStringLiteral("\\`");
        else if (ch == QLatin1Char('%')) q += QStringLiteral("%%");
        else if (ch == QLatin1Char('\n')) q += QStringLiteral("\\n");
        else if (ch == QLatin1Char('\r')) q += QStringLiteral("\\r");
        else if (ch == QLatin1Char('\t')) q += QStringLiteral("\\t");
        else if (ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            q += QLatin1Char(' ');
        else q += ch;
    }
    return QLatin1Char('"') + q + QLatin1Char('"');
}

// A plain desktop-entry string value (Name/Icon/
// X-GlassOS-InstalledFrom): escape backslash and the
// line-breaking controls with the spec's escapes so the
// value stays on its own line and round-trips through
// QSettings/GLib parsing. InstalledFrom is the entry's
// last line, so an unescaped newline in the source path
// put a duplicate Exec= after the real one, and the
// duplicate wins (batch1170).
QString desktopValue(const QString& in) {
    QString out;
    for (const QChar ch : in) {
        if (ch == QLatin1Char('\\')) out += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('\n'))
            out += QStringLiteral("\\n");
        else if (ch == QLatin1Char('\r'))
            out += QStringLiteral("\\r");
        else if (ch == QLatin1Char('\t'))
            out += QStringLiteral("\\t");
        else if (ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            out += QLatin1Char(' ');
        else out += ch;
    }
    return out;
}

} // namespace

Roots systemRoots() {
    using SP = QStandardPaths;
    Roots r;
    r.applicationsDir =
        QDir::homePath() + QStringLiteral("/Applications");
    // The Launcher (shell AppsModel) scans
    // QStandardPaths::ApplicationsLocation, whose writable
    // entry is ~/.local/share/applications.
    r.desktopDir =
        SP::writableLocation(SP::ApplicationsLocation);
    if (r.desktopDir.isEmpty())
        r.desktopDir = QDir::homePath()
            + QStringLiteral("/.local/share/applications");
    r.iconDir = SP::writableLocation(SP::GenericDataLocation)
        + QStringLiteral("/icons/hicolor/256x256/apps");
    return r;
}

Candidate inspectShallow(const QString& path) {
    Candidate c;
    c.sourcePath = path;
    const QFileInfo fi(path);
    if (fi.isDir() && isAppDirName(fi.fileName()))
        return inspectAppDir(path);
    if (fi.isFile() && isAppImageName(fi.fileName())
        && fileIsElf(path)) {
        c.ok = true;
        c.kind = QStringLiteral("appimage");
        c.appName = displayName(fi.fileName());
    }
    return c;
}

Candidate inspect(const QString& path) {
    Candidate c = inspectShallow(path);
    if (c.ok || !c.error.isEmpty()) return c;
    if (QFileInfo(path).isFile())
        return inspectArchive(path);
    return c;
}

QString installedPathFor(const Candidate& c,
                         const Roots& roots) {
    const bool appDir = c.kind.endsWith(QStringLiteral("appdir"));
    return QDir(roots.applicationsDir)
        .filePath(c.appName
                  + (appDir ? QStringLiteral(".app")
                            : QStringLiteral(".AppImage")));
}

bool isInstalledLocation(const Candidate& c,
                         const Roots& roots) {
    if (c.kind != QStringLiteral("appimage")
        && c.kind != QStringLiteral("appdir"))
        return false;
    return cleanAbs(QFileInfo(c.sourcePath).absolutePath())
        == cleanAbs(roots.applicationsDir);
}

bool alreadyInstalled(const Candidate& c, const Roots& roots) {
    return QFileInfo::exists(installedPathFor(c, roots));
}

QString launchPathFor(const Candidate& c, const Roots& roots) {
    const QString dest = installedPathFor(c, roots);
    if (c.kind.endsWith(QStringLiteral("appdir")))
        return c.execRel.isEmpty()
            ? QString()
            : QDir(dest).filePath(c.execRel);
    return dest;
}

QString desktopFileName(const QString& appName) {
    return slug(appName) + QStringLiteral(".desktop");
}

Result install(const Candidate& c, const Roots& roots) {
    Result res;
    if (!c.ok) {
        res.error = c.error.isEmpty()
            ? QStringLiteral("That is not an installable app.")
            : c.error;
        return res;
    }
    for (const QString& dir : {roots.applicationsDir,
                               roots.desktopDir,
                               roots.iconDir})
        if (!QDir().mkpath(dir)) {
            res.error = QStringLiteral("Could not create %1.")
                            .arg(dir);
            return res;
        }

    const QString dest = installedPathFor(c, roots);
    const QString stage = QDir(roots.applicationsDir).filePath(
        QStringLiteral(".%1.installing-%2")
            .arg(QFileInfo(dest).fileName())
            .arg(QCoreApplication::applicationPid()));
    removeTreeQuiet(stage);
    QString error;

    // Stage the payload beside the destination.
    if (c.kind == QStringLiteral("appimage")) {
        if (!QFile::copy(c.sourcePath, stage))
            error = QStringLiteral("Could not copy %1.")
                        .arg(QFileInfo(c.sourcePath).fileName());
    } else if (c.kind == QStringLiteral("appdir")) {
        copyTree(c.sourcePath, stage, &error);
    } else {
        const ArchiveBrowse::Listing listing =
            ArchiveBrowse::listArchive(c.sourcePath);
        if (!listing.ok) {
            error = listing.error;
        } else if (c.kind
                   == QStringLiteral("archive-appimage")) {
            bool found = false;
            for (const ArchiveBrowse::Entry& e :
                 listing.entries)
                if (e.path == c.innerPath && !e.isDir) {
                    found = true;
                    writeEntryBytes(c.sourcePath, e, stage,
                                    &error);
                }
            if (!found && error.isEmpty())
                error = QStringLiteral(
                    "The app is no longer inside %1.")
                            .arg(QFileInfo(c.sourcePath)
                                     .fileName());
        } else { // archive-appdir
            const QString prefix =
                c.innerPath + QLatin1Char('/');
            qint64 total = 0;
            if (!QDir().mkpath(stage))
                error = QStringLiteral("Could not create %1.")
                            .arg(stage);
            for (const ArchiveBrowse::Entry& e :
                 listing.entries) {
                if (!error.isEmpty()) break;
                if (!e.path.startsWith(prefix)) continue;
                if (e.isSymlink || e.isHardlink
                    || e.isSpecial || e.encrypted) {
                    error = QStringLiteral(
                        "Refused: %1 contains a link or "
                        "special entry inside the app, which "
                        "could redirect the install outside "
                        "Applications.")
                                .arg(QFileInfo(c.sourcePath)
                                         .fileName());
                    break;
                }
                const QString rel = e.path.mid(prefix.size());
                if (rel.isEmpty()) continue;
                if (e.isDir) {
                    QDir().mkpath(QDir(stage).filePath(rel));
                    continue;
                }
                total += e.size;
                if (total > kMaxBundleBytes) {
                    error = QStringLiteral(
                        "That app is too large to install "
                        "from an archive here.");
                    break;
                }
                writeEntryBytes(c.sourcePath, e,
                                QDir(stage).filePath(rel),
                                &error);
            }
        }
    }
    if (!error.isEmpty()) {
        removeTreeQuiet(stage);
        res.error = error;
        return res;
    }

    // The installed executable must be executable.
    const bool appDir = c.kind.endsWith(QStringLiteral("appdir"));
    const QString stagedExec =
        appDir ? QDir(stage).filePath(c.execRel) : stage;
    QFile(stagedExec).setPermissions(
        QFileDevice::ReadOwner | QFileDevice::WriteOwner
        | QFileDevice::ExeOwner | QFileDevice::ReadGroup
        | QFileDevice::ExeGroup | QFileDevice::ReadOther
        | QFileDevice::ExeOther);

    // Bundle icon, when the payload carries one.
    QString iconValue = QStringLiteral("application-x-executable");
    if (appDir && !c.iconRel.isEmpty()) {
        const QString iconSrc = QDir(stage).filePath(c.iconRel);
        const QString ext =
            QFileInfo(c.iconRel).suffix().toLower();
        const QString iconDst = QDir(roots.iconDir).filePath(
            slug(c.appName) + QLatin1Char('.') + ext);
        if (QFileInfo(iconSrc).isFile()) {
            QFile::remove(iconDst);
            if (QFile::copy(iconSrc, iconDst))
                iconValue = iconDst;
        }
    }

    // Desktop entry, staged in its own folder first so the
    // final rename is atomic; written last, after the
    // payload swap, so the Launcher never sees an entry
    // pointing at a half-installed app.
    const QString execPath =
        appDir ? QDir(dest).filePath(c.execRel) : dest;
    const QString entryText =
        QStringLiteral(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=%1\n"
            "Exec=%2\n"
            "Icon=%3\n"
            "Terminal=false\n"
            "Categories=Utility;\n"
            "X-GlassOS-InstalledFrom=%4\n")
            .arg(desktopValue(c.appName), execQuote(execPath),
                 desktopValue(iconValue),
                 desktopValue(c.sourcePath));
    const QString desktopPath =
        QDir(roots.desktopDir).filePath(desktopFileName(c.appName));
    const QString desktopStage = desktopPath
        + QStringLiteral(".installing-%1")
              .arg(QCoreApplication::applicationPid());
    {
        QSaveFile f(desktopStage);
        if (!f.open(QIODevice::WriteOnly)
            || f.write(entryText.toUtf8()) < 0
            || !f.commit()) {
            removeTreeQuiet(stage);
            res.error = QStringLiteral(
                "Could not register %1 with the Launcher.")
                            .arg(c.appName);
            return res;
        }
    }

    // Swap the payload into place, keeping the previous
    // install restorable until the new one has landed.
    res.replaced = QFileInfo::exists(dest);
    const QString oldStage = QDir(roots.applicationsDir).filePath(
        QStringLiteral(".%1.replaced-%2")
            .arg(QFileInfo(dest).fileName())
            .arg(QCoreApplication::applicationPid()));
    removeTreeQuiet(oldStage);
    if (res.replaced && !QFile::rename(dest, oldStage)) {
        removeTreeQuiet(stage);
        QFile::remove(desktopStage);
        res.error = QStringLiteral(
            "Could not replace the existing %1 in "
            "Applications.")
                        .arg(c.appName);
        return res;
    }
    if (!QFile::rename(stage, dest)) {
        if (res.replaced) QFile::rename(oldStage, dest);
        removeTreeQuiet(stage);
        QFile::remove(desktopStage);
        res.error = QStringLiteral(
            "Could not move %1 into Applications.")
                        .arg(c.appName);
        return res;
    }
    removeTreeQuiet(oldStage);

    QFile::remove(desktopPath);
    if (!QFile::rename(desktopStage, desktopPath)) {
        res.error = QStringLiteral(
            "%1 is in Applications, but registering it with "
            "the Launcher failed.")
                        .arg(c.appName);
        res.installedPath = dest;
        return res;
    }
    QFile(desktopPath).setPermissions(
        QFileDevice::ReadOwner | QFileDevice::WriteOwner
        | QFileDevice::ExeOwner | QFileDevice::ReadGroup
        | QFileDevice::ExeGroup | QFileDevice::ReadOther
        | QFileDevice::ExeOther);
    res.ok = true;
    res.installedPath = dest;
    res.desktopPath = desktopPath;
    return res;
}

Result install(const Candidate& c) {
    return install(c, systemRoots());
}

} // namespace AppInstall
