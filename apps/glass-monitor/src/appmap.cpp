#include "appmap.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace monitorapp {
namespace {

// Split an Exec= line honouring double quotes (desktop-entry spec:
// arguments may be quoted; field codes %f/%U/... are dropped by
// the caller when picking the program token).
QStringList splitExec(const QString& exec) {
    QStringList out;
    QString cur;
    bool quoted = false;
    for (int i = 0; i < exec.size(); i++) {
        const QChar c = exec[i];
        if (c == QLatin1Char('\\') && quoted && i + 1 < exec.size()) {
            cur += exec[++i];
        } else if (c == QLatin1Char('"')) {
            quoted = !quoted;
        } else if (!quoted && c.isSpace()) {
            if (!cur.isEmpty()) { out << cur; cur.clear(); }
        } else {
            cur += c;
        }
    }
    if (!cur.isEmpty()) out << cur;
    return out;
}

// Wrappers that prefix the real program in Exec= lines; the app
// process runs the wrapped binary, not the wrapper.
bool isWrapper(const QString& base) {
    static const QStringList wrappers = {
        QStringLiteral("env"), QStringLiteral("pkexec"),
        QStringLiteral("sudo"), QStringLiteral("flatpak"),
        QStringLiteral("snap"), QStringLiteral("sh"),
        QStringLiteral("bash"), QStringLiteral("dbus-launch")};
    return wrappers.contains(base);
}

// Program token of an Exec= line; *programPath (when given)
// receives it verbatim iff it is an absolute path — the exact
// binary the entry launches. Bare names (PATH lookup) and the
// flatpak/snap synthesised id leave it empty.
QString programBase(const QString& exec, QString* programPath = nullptr) {
    if (programPath) programPath->clear();
    const QStringList tokens = splitExec(exec);
    for (int i = 0; i < tokens.size(); i++) {
        QString tok = tokens[i];
        if (tok.startsWith(QLatin1Char('%'))) continue; // field code
        if (tok.contains(QLatin1Char('=')) && !tok.contains(QLatin1Char('/')))
            continue; // env VAR=value assignment
        const QString base = QFileInfo(tok).fileName();
        if (isWrapper(base)) {
            // flatpak run org.example.App / snap run app: the app id
            // token names the desktop file, not a process; the real
            // binary basename usually matches its last component.
            if ((base == QStringLiteral("flatpak")
                 || base == QStringLiteral("snap"))
                && i + 2 < tokens.size()
                && tokens[i + 1] == QStringLiteral("run"))
                return tokens[i + 2].section(QLatin1Char('.'), -1)
                    .toLower();
            continue;
        }
        if (programPath && tok.startsWith(QLatin1Char('/')))
            *programPath = QDir::cleanPath(tok);
        return base;
    }
    return QString();
}

bool isInterpreter(const QString& base) {
    static const QStringList interpreters = {
        QStringLiteral("python"), QStringLiteral("python3"),
        QStringLiteral("perl"), QStringLiteral("ruby"),
        QStringLiteral("node"), QStringLiteral("php"),
        QStringLiteral("lua"), QStringLiteral("sh"),
        QStringLiteral("bash"), QStringLiteral("zsh")};
    if (interpreters.contains(base)) return true;
    // python3.12 style versioned interpreters.
    return base.startsWith(QStringLiteral("python3."))
        || base.startsWith(QStringLiteral("python2."));
}

// Icon files we will ever hand to the QML image loader. Anything
// else in Icon= (a script, a desktop file, a random image format
// the loader would sniff) is refused, not resolved.
bool hasAllowedIconExt(const QString& path) {
    const QString lower = path.toLower();
    return lower.endsWith(QStringLiteral(".svg"))
        || lower.endsWith(QStringLiteral(".png"))
        || lower.endsWith(QStringLiteral(".xpm"));
}

// Canonical path of `path` iff it is a real file sitting under one
// of `dirs` (canonicalised too, so a symlink inside an icon dir
// pointing out of it does not smuggle an arbitrary file in).
QString canonicalUnder(const QString& path, const QStringList& dirs) {
    const QFileInfo fi(path);
    if (!fi.isFile()) return QString();
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty()) return QString();
    for (const QString& d : dirs) {
        const QString root = QFileInfo(d).canonicalFilePath();
        if (!root.isEmpty()
            && canon.startsWith(root + QLatin1Char('/')))
            return canon;
    }
    return QString();
}

// Security batch376: scan() QFile-opened and readAll()ed every
// *.desktop under the XDG application dirs with no type or size
// bound, so a planted FIFO hung Activity Monitor on open, a
// /dev/zero symlink streamed unbounded into memory, and a huge
// entry was read whole just to name a process row. Judge the
// opened fd (symlink-swap-proof): regular file only, 1 MiB cap
// (real desktop entries are a few KiB), bounded read; anything
// else is skipped and the real entries beside it still map.
bool readBoundedDesktop(const QString& path, QByteArray* out) {
    constexpr qint64 kMaxDesktopBytes = 1024 * 1024;
    const int fd = ::open(QFile::encodeName(path).constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)
        || st.st_size > kMaxDesktopBytes) {
        ::close(fd);
        return false;
    }
    QByteArray data;
    data.reserve(int(st.st_size));
    char buf[16384];
    while (data.size() <= kMaxDesktopBytes) {
        const ssize_t n = ::read(
            fd, buf,
            size_t(qMin<qint64>(qint64(sizeof(buf)),
                                kMaxDesktopBytes + 1 - data.size())));
        if (n < 0) {
            if (errno == EINTR) continue;
            ::close(fd);
            return false;
        }
        if (n == 0) break;
        data.append(buf, int(n));
        if (data.size() > kMaxDesktopBytes) {
            ::close(fd);
            return false;
        }
    }
    ::close(fd);
    *out = data;
    return true;
}

} // namespace

bool parseDesktopEntry(const QByteArray& bytes, QString* execBase,
                       AppInfo* info) {
    QString name, icon, exec, tryExec, type;
    bool noDisplay = false, hidden = false, inEntry = false;
    for (const QByteArray& raw : bytes.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            inEntry = line == QStringLiteral("[Desktop Entry]");
            continue;
        }
        if (!inEntry) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        if (key == QStringLiteral("Name") && name.isEmpty()) name = value;
        else if (key == QStringLiteral("Icon")) icon = value;
        else if (key == QStringLiteral("Exec")) exec = value;
        else if (key == QStringLiteral("TryExec")) tryExec = value;
        else if (key == QStringLiteral("Type")) type = value;
        else if (key == QStringLiteral("NoDisplay"))
            noDisplay = value == QStringLiteral("true");
        else if (key == QStringLiteral("Hidden"))
            hidden = value == QStringLiteral("true");
    }
    if (name.isEmpty() || exec.isEmpty() || noDisplay || hidden)
        return false;
    if (!type.isEmpty() && type != QStringLiteral("Application"))
        return false;
    QString execPath;
    QString base = programBase(exec, &execPath);
    if (base.isEmpty() && !tryExec.isEmpty()) {
        base = QFileInfo(tryExec).fileName();
        if (tryExec.startsWith(QLatin1Char('/')))
            execPath = QDir::cleanPath(tryExec);
    }
    if (base.isEmpty()) return false;
    if (execBase) *execBase = base;
    if (info) {
        info->appName = name;
        info->iconName = icon;
        info->iconPath.clear();
        info->execPath = execPath;
        info->isApp = true;
        info->systemEntry = false; // scan() stamps provenance
    }
    return true;
}

namespace {

// Kernel exe target without the " (deleted)" suffix.
QString cleanExeTarget(const QString& exeTarget) {
    QString target = exeTarget;
    const QString deleted = QStringLiteral(" (deleted)");
    if (target.endsWith(deleted))
        target.chop(deleted.size());
    return target;
}

// Canonical form of a vouching path: symlinks resolved, so a
// script reached through a link under /usr that points into a
// home dir vouches as the home file it really is, not as a
// system install. A path that does not exist (deleted binary,
// entry for an uninstalled program) has no canonical form and
// keeps its cleaned spelling — the kernel exe target of a plain
// binary is already resolved, so only script/exact-match
// spellings needed this.
QString canonicalOrClean(const QString& path) {
    if (path.isEmpty()) return QString();
    const QString clean = QDir::cleanPath(cleanExeTarget(path));
    const QString canon = QFileInfo(clean).canonicalFilePath();
    return canon.isEmpty() ? clean : canon;
}

// True when `canon` (already canonicalOrClean'd) sits in the
// user's home dir. A system entry whose Exec= program resolves
// into home lends its identity to a user-owned file the user can
// replace at will, so exact-match vouching refuses it even when
// both sides canonicalise to the same home target.
bool underHome(const QString& canon) {
    const QString home = QFileInfo(QDir::homePath()).canonicalFilePath();
    return !home.isEmpty() && home != QStringLiteral("/")
        && canon.startsWith(home + QLatin1Char('/'));
}

// Script argument of an interpreter cmdline, verbatim, or empty
// when there is none to name honestly (-c code / -m module: the
// next token is code, not a program file).
QString interpreterScript(const QStringList& cmdline) {
    for (int i = 1; i < cmdline.size(); i++) {
        const QString arg = cmdline[i];
        if (arg == QStringLiteral("-c")
            || arg == QStringLiteral("-m"))
            break;
        if (arg.startsWith(QLatin1Char('-'))) continue;
        if (!QFileInfo(arg).fileName().isEmpty()) return arg;
        break;
    }
    return QString();
}

} // namespace

QString exeBaseName(const QString& exeTarget,
                    const QStringList& cmdline,
                    const QString& comm) {
    QString base = QFileInfo(cleanExeTarget(exeTarget)).fileName();
    if (base.isEmpty() && !cmdline.isEmpty())
        base = QFileInfo(cmdline.first()).fileName();
    if (isInterpreter(base)) {
        // python3 /path/to/tool.py -> tool.py; -c/-m keep the
        // interpreter name (no program file to name honestly).
        const QString script = interpreterScript(cmdline);
        if (!script.isEmpty())
            return QFileInfo(script).fileName();
    }
    if (base.isEmpty()) base = comm;
    return base;
}

bool isTrustedInstallPath(const QString& exePath) {
    const QString clean = canonicalOrClean(exePath);
    return clean.startsWith(QStringLiteral("/usr/"))
        || clean.startsWith(QStringLiteral("/opt/"));
}

QString exeIdentityPath(const QString& exeTarget,
                        const QStringList& cmdline) {
    const QString target = cleanExeTarget(exeTarget);
    const QString base = QFileInfo(target).fileName();
    // No kernel exe target: the basename came from cmdline/comm,
    // both process-controlled. Nothing vouches for it.
    if (base.isEmpty()) return QString();
    if (isInterpreter(base)) {
        const QString script = interpreterScript(cmdline);
        if (!script.isEmpty()) {
            // The row names the script, so the script's own
            // location must vouch — not the interpreter's. Only
            // an absolute path can; a relative one resolves
            // against an unknown cwd.
            if (!script.startsWith(QLatin1Char('/')))
                return QString();
            return canonicalOrClean(script);
        }
        // -c/-m: the row names the interpreter itself.
    }
    // Plain binary: the kernel exe target is already resolved,
    // so its cleaned spelling is the identity (lookup still
    // canonicalises before vouching).
    return QDir::cleanPath(target);
}

AppMap::AppMap() {
    const QStringList dataDirs =
        QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    // Identity precedence is deliberately NOT XDG launch
    // precedence: system application/icon dirs are scanned before
    // the user dir (~/.local/share), and scan() is first-wins, so
    // a user .desktop (or user icon theme) cannot spoof a system
    // app's name/icon in the process list. User entries still
    // fill gaps: an exec basename no system entry claims maps to
    // the user's own app entry as before.
    const QString userDir =
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    // Compare canonicalised, not raw strings: a symlinked or
    // trailing-slashed XDG_DATA_HOME entry must still be
    // recognised as the user dir, or it would be scanned as a
    // system dir (wrong precedence, and its entries would demand
    // a trusted exe path they can never have).
    auto canonDir = [](const QString& d) {
        const QString canon = QFileInfo(d).canonicalFilePath();
        return canon.isEmpty() ? QDir::cleanPath(d) : canon;
    };
    const QString userCanon = canonDir(userDir);
    QStringList ordered;
    for (const QString& d : dataDirs)
        if (canonDir(d) != userCanon) ordered << d;
    const int systemCount = ordered.size();
    ordered << userDir;
    QStringList appDirs, iconDirs;
    for (const QString& d : ordered) {
        appDirs << d + QStringLiteral("/applications");
        iconDirs << d + QStringLiteral("/icons");
    }
    iconDirs << QStringLiteral("/usr/share/pixmaps");
    m_iconDirs = iconDirs;
    scan(appDirs, systemCount);
}

AppMap::AppMap(const QStringList& applicationDirs,
               const QStringList& iconDirs, int systemDirCount)
    : m_iconDirs(iconDirs) {
    scan(applicationDirs, systemDirCount);
}

void AppMap::scan(const QStringList& applicationDirs,
                  int systemDirCount) {
    for (int dirIndex = 0; dirIndex < applicationDirs.size();
         dirIndex++) {
        const QString& dirPath = applicationDirs[dirIndex];
        QDir dir(dirPath);
        if (!dir.exists()) continue;
        const QStringList files = dir.entryList(
            {QStringLiteral("*.desktop")}, QDir::Files);
        for (const QString& file : files) {
            QByteArray bytes;
            if (!readBoundedDesktop(dir.filePath(file), &bytes))
                continue;
            QString base;
            AppInfo info;
            if (!parseDesktopEntry(bytes, &base, &info))
                continue;
            info.systemEntry = dirIndex < systemDirCount;
            // Earlier dirs win (callers pass system dirs before
            // the user dir — see AppMap()); within a dir the
            // first file for a basename wins (deterministic
            // enough for a display name/icon).
            if (!m_byExec.contains(base))
                m_byExec.insert(base, info);
            // Also key by desktop-file id basename (org.glassos.Music
            // style ids appear as comm/exe for some sandboxed apps).
            const QString id = QFileInfo(file).completeBaseName();
            if (!m_byExec.contains(id))
                m_byExec.insert(id, info);
        }
    }
}

QString AppMap::resolveIcon(const QString& iconName) const {
    if (iconName.isEmpty() || iconName.contains(QChar('\0')))
        return QString();
    auto cached = m_iconCache.find(iconName);
    if (cached != m_iconCache.end()) return *cached;
    // Icon= is attacker-controlled text from a .desktop file.
    // Trusted icon roots: the dirs we search anyway, plus the
    // system icon/pixmap dirs. An absolute Icon= path is honoured
    // only inside one of those, with an allowed extension, and
    // only at its canonical location. Every other form carrying
    // a path ('../', 'a/b', an absolute path outside the trusted
    // roots) is stripped to its basename and looked up in the
    // icon dirs like a theme name, so it can never resolve to a
    // file outside them.
    QStringList trusted = m_iconDirs;
    trusted << QStringLiteral("/usr/share/icons")
            << QStringLiteral("/usr/share/pixmaps");
    trusted.removeDuplicates();
    QString name = iconName;
    if (name.startsWith(QLatin1Char('/'))) {
        if (hasAllowedIconExt(name)) {
            const QString canon = canonicalUnder(name, trusted);
            if (!canon.isEmpty()) {
                m_iconCache.insert(iconName, canon);
                return canon;
            }
        }
        name = QFileInfo(name).fileName();
    } else if (name.contains(QLatin1Char('/'))) {
        name = QFileInfo(name).fileName();
    }
    // Theme names carry no extension (org.glassos.Music); a
    // basename that does must carry an allowed one, which is
    // then stripped for the theme search below.
    if (hasAllowedIconExt(name))
        name.chop(4);
    else if (name.contains(QLatin1Char('.'))
             && !name.startsWith(QLatin1Char('.'))) {
        // Dotted names are normal (reverse-DNS ids); only refuse
        // a trailing extension we recognise as a file type we
        // will not load. The search below appends .svg/.png/.xpm
        // itself, so nothing else can ever be returned.
        static const QStringList refused = {
            QStringLiteral(".jpg"), QStringLiteral(".jpeg"),
            QStringLiteral(".gif"), QStringLiteral(".webp"),
            QStringLiteral(".ico"), QStringLiteral(".bmp"),
            QStringLiteral(".tif"), QStringLiteral(".tiff"),
            QStringLiteral(".desktop"), QStringLiteral(".sh"),
            QStringLiteral(".exe"), QStringLiteral(".html")};
        const QString lower = name.toLower();
        for (const QString& ext : refused)
            if (lower.endsWith(ext)) {
                m_iconCache.insert(iconName, QString());
                return QString();
            }
    }
    if (name.isEmpty() || name == QStringLiteral(".")
        || name == QStringLiteral("..")) {
        m_iconCache.insert(iconName, QString());
        return QString();
    }
    QString found;
    // Theme layout: <icons>/<theme>/<size>/apps/<name>.<ext> and
    // <icons>/<theme>/apps/<size>/<name>.<ext>; pixmaps is flat.
    // Prefer scalable, then the largest raster we stumble on —
    // rows draw at 16px, any real file beats a generic glyph.
    const QStringList exts = {QStringLiteral(".svg"),
                              QStringLiteral(".png"),
                              QStringLiteral(".xpm")};
    for (const QString& root : m_iconDirs) {
        if (!found.isEmpty()) break;
        QDir rootDir(root);
        if (!rootDir.exists()) continue;
        for (const QString& ext : exts) {
            const QString flat = rootDir.filePath(name + ext);
            const QString canon = canonicalUnder(flat, {root});
            if (!canon.isEmpty()) { found = canon; break; }
        }
        if (!found.isEmpty()) break;
        QStringList themes = rootDir.entryList(
            QDir::Dirs | QDir::NoDotAndDotDot);
        // hicolor is the fallback theme every app icon lands in;
        // checking it first avoids scanning every installed theme
        // for the common case.
        if (themes.removeAll(QStringLiteral("hicolor")) > 0)
            themes.prepend(QStringLiteral("hicolor"));
        for (const QString& theme : themes) {
            if (!found.isEmpty()) break;
            QDir themeDir(rootDir.filePath(theme));
            const QStringList sizes = themeDir.entryList(
                QDir::Dirs | QDir::NoDotAndDotDot);
            // scalable first, then descending numeric sizes.
            QStringList ordered = sizes;
            std::sort(ordered.begin(), ordered.end(),
                      [](const QString& a, const QString& b) {
                          if (a == QStringLiteral("scalable")) return true;
                          if (b == QStringLiteral("scalable")) return false;
                          return a.section(QLatin1Char('x'), 0, 0).toInt()
                              > b.section(QLatin1Char('x'), 0, 0).toInt();
                      });
            for (const QString& size : ordered) {
                for (const QString& ext : exts) {
                    const QStringList candidates = {
                        themeDir.filePath(size + QStringLiteral("/apps/")
                                          + name + ext),
                        themeDir.filePath(QStringLiteral("apps/") + size
                                          + QLatin1Char('/') + name + ext)};
                    for (const QString& c : candidates) {
                        const QString canon =
                            canonicalUnder(c, {root});
                        if (!canon.isEmpty()) { found = canon; break; }
                    }
                    if (!found.isEmpty()) break;
                }
                if (!found.isEmpty()) break;
            }
        }
    }
    m_iconCache.insert(iconName, found);
    return found;
}

AppInfo AppMap::lookup(const QString& exeBase,
                       const QString& exePath) const {
    auto it = m_byExec.find(exeBase);
    if (it == m_byExec.end()) return AppInfo{};
    AppInfo info = *it;
    if (info.systemEntry) {
        // A system app's name/icon is lent only to the real
        // installed binary: a trusted install path, or exactly
        // the absolute program the entry launches (snap-style
        // Exec=/snap/bin/... outside /usr and /opt). A
        // same-basename copy elsewhere — ~/glass-music — keeps
        // its own basename and no icon.
        // Compare canonical forms: an Exec= symlink to the real
        // binary (snap-style /snap/bin/...) still exact-matches
        // the kernel-resolved exe, while a link under a trusted
        // spelling that resolves into home vouches for nothing —
        // trusted check sees the home target, and exact match
        // refuses a home target outright.
        const QString clean = canonicalOrClean(exePath);
        const bool vouched = isTrustedInstallPath(clean)
            || (!info.execPath.isEmpty() && !underHome(clean)
                && clean == canonicalOrClean(info.execPath));
        if (!vouched) return AppInfo{};
    }
    info.iconPath = resolveIcon(info.iconName);
    return info;
}

AppInfo AppMap::lookup(const QString& exeBase) const {
    return lookup(exeBase, QString());
}

} // namespace monitorapp
