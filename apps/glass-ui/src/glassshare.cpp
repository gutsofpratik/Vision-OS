#include "glassshare.h"
#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

struct App {
    QString id, name, icon, exec, desktopPath, workingDir;
    QStringList mimeTypes, categories;
    bool terminal = false;
};

QStringList splitList(const QString& v) {
    QStringList out;
    for (const QString& p : v.split(QLatin1Char(';')))
        if (!p.trimmed().isEmpty()) out.append(p.trimmed());
    return out;
}

// Security batch361: .desktop / mimeapps.list entries are
// scanned fresh on every share-sheet open, and the user data
// root is writable by anything running as the user. A planted
// entry symlinked to a FIFO blocked QFile::open/readLine (and
// the whole sheet, in Files/Photos/Browser) forever; a huge
// regular entry streamed unbounded into memory. Open
// non-blocking, judge the opened fd (never the pathname, so a
// symlink swap cannot race the check): regular file only,
// 1 MiB cap -- real desktop entries are a few KiB.
QHash<QString, QString> readSection(const QString& path,
                                    const QString& section) {
    QHash<QString, QString> kv;
    const int fd = ::open(path.toLocal8Bit().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return kv;
    struct stat st {};
    constexpr qint64 kMaxEntryBytes = 1024 * 1024;
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)
            || st.st_size > kMaxEntryBytes) {
        ::close(fd);
        return kv;
    }
    QByteArray raw;
    raw.reserve(int(st.st_size) + 1);
    char buf[16384];
    for (;;) {
        const ssize_t got = ::read(fd, buf, sizeof(buf));
        if (got < 0) { ::close(fd); return kv; }
        if (got == 0) break;
        raw.append(buf, int(got));
        if (raw.size() > kMaxEntryBytes) { ::close(fd); return kv; }
    }
    ::close(fd);
    bool in = false;
    for (const QByteArray& rawLine : raw.split('\n')) {
        const QString line = QString::fromUtf8(rawLine).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        if (line.startsWith(QLatin1Char('['))) {
            in = line == QLatin1Char('[') + section + QLatin1Char(']');
            continue;
        }
        if (!in) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0) kv.insert(line.left(eq).trimmed(),
                              line.mid(eq + 1).trimmed());
    }
    return kv;
}

QString localised(const QHash<QString, QString>& kv, const QString& key) {
    const QString locale = QLocale::system().name();
    const QString lang = locale.section(QLatin1Char('_'), 0, 0);
    for (const QString& k : {key + QLatin1Char('[') + locale + QLatin1Char(']'),
                             key + QLatin1Char('[') + lang + QLatin1Char(']'),
                             key})
        if (kv.contains(k)) return kv.value(k);
    return {};
}

bool truthy(const QString& v) {
    return v.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
}

bool desktopMatches(const QStringList& list) {
    const QStringList cur = qEnvironmentVariable("XDG_CURRENT_DESKTOP")
                                .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString& w : list)
        for (const QString& h : cur)
            if (w.compare(h, Qt::CaseInsensitive) == 0) return true;
    return false;
}

// XDG data roots, user first. Flatpak/Snap export dirs are real
// install locations for WhatsApp-class apps, so they count as
// installed exactly like /usr/share/applications does.
QStringList dataRoots() {
    QStringList roots;
    QString home = qEnvironmentVariable("XDG_DATA_HOME");
    if (home.isEmpty()) home = QDir::homePath() + QStringLiteral("/.local/share");
    roots.append(home);
    roots.append(home + QStringLiteral("/flatpak/exports/share"));
    const QString dirs = qEnvironmentVariable(
        "XDG_DATA_DIRS", QStringLiteral("/usr/local/share:/usr/share"));
    roots += dirs.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    roots.append(QStringLiteral("/var/lib/flatpak/exports/share"));
    roots.append(QStringLiteral("/var/lib/snapd/desktop"));
    roots.removeDuplicates();
    return roots;
}

// Fresh scan on every call: adaptivity is the feature. A few
// hundred small INI files parse in milliseconds; caching is
// what made removed apps linger, so there is none.
QList<App> scanApps() {
    QList<App> apps;
    QSet<QString> seen;
    for (const QString& root : dataRoots()) {
        const QString base = QDir(root).filePath(QStringLiteral("applications"));
        QDirIterator it(base, {QStringLiteral("*.desktop")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QString id = QDir(base).relativeFilePath(path);
            id.replace(QLatin1Char('/'), QLatin1Char('-'));
            if (seen.contains(id)) continue;
            seen.insert(id); // first root wins; Hidden shadows too
            const auto kv = readSection(path, QStringLiteral("Desktop Entry"));
            if (kv.isEmpty() || truthy(kv.value(QStringLiteral("Hidden"))))
                continue;
            const QString type = kv.value(QStringLiteral("Type"));
            if (!type.isEmpty() && type != QStringLiteral("Application"))
                continue;
            if (truthy(kv.value(QStringLiteral("NoDisplay")))) continue;
            const QStringList only = splitList(kv.value(QStringLiteral("OnlyShowIn")));
            if (!only.isEmpty() && !desktopMatches(only)) continue;
            const QStringList notIn = splitList(kv.value(QStringLiteral("NotShowIn")));
            if (!notIn.isEmpty() && desktopMatches(notIn)) continue;
            const QString tryExec = kv.value(QStringLiteral("TryExec"));
            if (!tryExec.isEmpty()) {
                const bool ok = tryExec.contains(QLatin1Char('/'))
                    ? QFileInfo(tryExec).isExecutable()
                    : !QStandardPaths::findExecutable(tryExec).isEmpty();
                if (!ok) continue;
            }
            App app;
            app.id = id;
            app.name = localised(kv, QStringLiteral("Name"));
            app.icon = kv.value(QStringLiteral("Icon"));
            app.exec = kv.value(QStringLiteral("Exec"));
            app.desktopPath = path;
            app.workingDir = kv.value(QStringLiteral("Path"));
            app.terminal = truthy(kv.value(QStringLiteral("Terminal")));
            app.mimeTypes = splitList(kv.value(QStringLiteral("MimeType")));
            for (QString& m : app.mimeTypes) m = m.toLower();
            app.categories = splitList(kv.value(QStringLiteral("Categories")));
            if (!app.name.isEmpty() && !app.exec.isEmpty() && !app.terminal)
                apps.append(app);
        }
    }
    std::sort(apps.begin(), apps.end(), [](const App& a, const App& b) {
        const int c = a.name.compare(b.name, Qt::CaseInsensitive);
        return c != 0 ? c < 0 : a.id < b.id;
    });
    return apps;
}

QString iconUrlFor(const App& app) {
    if (app.icon.isEmpty()) return {};
    if (app.icon.startsWith(QLatin1Char('/'))) {
        return QFileInfo(app.icon).isFile()
            ? QUrl::fromLocalFile(app.icon).toString() : QString();
    }
    QString stem = app.icon;
    for (const QString& ext : {QStringLiteral(".svg"), QStringLiteral(".png"),
                               QStringLiteral(".xpm")})
        if (stem.endsWith(ext)) stem.chop(ext.size());
    const QStringList names = stem.endsWith(QStringLiteral("-symbolic"))
        ? QStringList{stem, stem.left(stem.size() - 9)}
        : QStringList{stem};
    const QStringList sizes = {QStringLiteral("scalable"),
        QStringLiteral("512x512"), QStringLiteral("256x256"),
        QStringLiteral("128x128"), QStringLiteral("96x96"),
        QStringLiteral("64x64"), QStringLiteral("48x48"),
        QStringLiteral("32x32")};
    const QStringList exts = {QStringLiteral("svg"), QStringLiteral("png"),
                              QStringLiteral("xpm")};
    // hicolor first in every root, then any other theme, then
    // pixmaps -- the app's own artwork, never a generic glyph
    // when the installed icon file exists.
    for (const QString& root : dataRoots()) {
        for (const QString& name : names)
            for (const QString& size : sizes)
                for (const QString& ext : exts) {
                    const QString p = QStringLiteral("%1/icons/hicolor/%2/apps/%3.%4")
                                          .arg(root, size, name, ext);
                    if (QFileInfo(p).isFile())
                        return QUrl::fromLocalFile(p).toString();
                }
    }
    for (const QString& root : dataRoots()) {
        const QDir icons(QDir(root).filePath(QStringLiteral("icons")));
        for (const QString& theme : icons.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (theme == QStringLiteral("hicolor")) continue;
            for (const QString& name : names)
                for (const QString& size : sizes)
                    for (const QString& ext : exts) {
                        const QString p = QStringLiteral("%1/icons/%2/%3/apps/%4.%5")
                                              .arg(root, theme, size, name, ext);
                        if (QFileInfo(p).isFile())
                            return QUrl::fromLocalFile(p).toString();
                    }
        }
        for (const QString& name : names)
            for (const QString& ext : exts) {
                const QString p = QStringLiteral("%1/pixmaps/%2.%3")
                                      .arg(root, name, ext);
                if (QFileInfo(p).isFile())
                    return QUrl::fromLocalFile(p).toString();
            }
    }
    return {};
}

bool declares(const App& app, const QString& mime) {
    return app.mimeTypes.contains(mime);
}
bool declaresAny(const App& app, const QStringList& mimes) {
    for (const QString& m : mimes) if (declares(app, m)) return true;
    return false;
}
bool hasCategory(const App& app, const QString& cat) {
    for (const QString& c : app.categories)
        if (c.compare(cat, Qt::CaseInsensitive) == 0) return true;
    return false;
}

// Known messenger identities: an entry that names itself
// WhatsApp/Telegram/... is a share target even when its
// Categories/MimeType are sparse (common for web wrappers).
QString messengerKey(const App& app) {
    const QString hay = (app.id + QLatin1Char(' ') + app.name).toLower();
    for (const QString& key : {QStringLiteral("whatsapp"),
             QStringLiteral("telegram"), QStringLiteral("signal"),
             QStringLiteral("discord"), QStringLiteral("slack"),
             QStringLiteral("element"), QStringLiteral("threema"),
             QStringLiteral("viber"), QStringLiteral("skype"),
             QStringLiteral("messenger"), QStringLiteral("matrix")})
        if (hay.contains(key)) return key;
    if (declaresAny(app, {QStringLiteral("x-scheme-handler/whatsapp"),
             QStringLiteral("x-scheme-handler/tg"),
             QStringLiteral("x-scheme-handler/signal"),
             QStringLiteral("x-scheme-handler/discord"),
             QStringLiteral("x-scheme-handler/sms")}))
        return QStringLiteral("chat");
    return {};
}

QString kindOf(const App& app) {
    if (!messengerKey(app).isEmpty() || hasCategory(app, QStringLiteral("Chat"))
        || hasCategory(app, QStringLiteral("InstantMessaging")))
        return QStringLiteral("messaging");
    if (declares(app, QStringLiteral("x-scheme-handler/mailto"))
        || hasCategory(app, QStringLiteral("Email")))
        return QStringLiteral("mail");
    if (declaresAny(app, {QStringLiteral("x-scheme-handler/http"),
                          QStringLiteral("x-scheme-handler/https")})
        || hasCategory(app, QStringLiteral("WebBrowser")))
        return QStringLiteral("browser");
    if (hasCategory(app, QStringLiteral("FileManager")))
        return QStringLiteral("files");
    return QStringLiteral("app");
}

bool declaresPayloadMime(const App& app, const QStringList& chain) {
    for (const QString& mime : chain) {
        const QString typePart = mime.section(QLatin1Char('/'), 0, 0);
        for (const QString& d : app.mimeTypes) {
            if (d == mime || d == QStringLiteral("*/*")) return true;
            if (d.endsWith(QStringLiteral("/*"))
                && d.section(QLatin1Char('/'), 0, 0) == typePart)
                return true;
        }
    }
    return false;
}

QStringList mimeChainForFiles(const QStringList& paths) {
    QStringList chain;
    QMimeDatabase db;
    for (const QString& p : paths) {
        // Extension first (a .png is image/png even before its
        // bytes sniff clean), content sniff as the fallback
        // for extensionless files.
        QMimeType mt = db.mimeTypeForFile(p, QMimeDatabase::MatchExtension);
        if (!mt.isValid() || mt.name() == QStringLiteral("application/octet-stream"))
            mt = db.mimeTypeForFile(p);
        QString mime = mt.name();
        if (mime.isEmpty()
            || mime == QStringLiteral("application/octet-stream")) {
            // No shared-mime-info cache reachable: common
            // extensions still classify honestly.
            static const QHash<QString, QString> byExt{
                {QStringLiteral("png"), QStringLiteral("image/png")},
                {QStringLiteral("jpg"), QStringLiteral("image/jpeg")},
                {QStringLiteral("jpeg"), QStringLiteral("image/jpeg")},
                {QStringLiteral("gif"), QStringLiteral("image/gif")},
                {QStringLiteral("webp"), QStringLiteral("image/webp")},
                {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},
                {QStringLiteral("bmp"), QStringLiteral("image/bmp")},
                {QStringLiteral("avif"), QStringLiteral("image/avif")},
                {QStringLiteral("heic"), QStringLiteral("image/heic")},
                {QStringLiteral("tiff"), QStringLiteral("image/tiff")},
                {QStringLiteral("mp4"), QStringLiteral("video/mp4")},
                {QStringLiteral("mov"), QStringLiteral("video/quicktime")},
                {QStringLiteral("mp3"), QStringLiteral("audio/mpeg")},
                {QStringLiteral("wav"), QStringLiteral("audio/wav")},
                {QStringLiteral("pdf"), QStringLiteral("application/pdf")},
                {QStringLiteral("txt"), QStringLiteral("text/plain")},
                {QStringLiteral("md"), QStringLiteral("text/markdown")},
                {QStringLiteral("html"), QStringLiteral("text/html")},
                {QStringLiteral("htm"), QStringLiteral("text/html")},
                {QStringLiteral("zip"), QStringLiteral("application/zip")}};
            mime = byExt.value(QFileInfo(p).suffix().toLower(),
                               QStringLiteral("application/octet-stream"));
        }
        if (!chain.contains(mime)) chain.append(mime);
        for (const QString& a : mt.allAncestors())
            if (!chain.contains(a)) chain.append(a);
    }
    return chain;
}

bool execHasCode(const App& app, const QString& codes) {
    for (int i = 0; i + 1 < app.exec.size(); ++i)
        if (app.exec.at(i) == QLatin1Char('%')
            && codes.contains(app.exec.at(i + 1)))
            return true;
    return false;
}

// The user's default handler for a mime (mimeapps.list) sorts
// first inside its kind: the Mail they chose leads the Mails.
QString defaultFor(const QString& mime) {
    QString configHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (configHome.isEmpty())
        configHome = QDir::homePath() + QStringLiteral("/.config");
    QStringList files{QDir(configHome).filePath(QStringLiteral("mimeapps.list"))};
    for (const QString& root : dataRoots())
        files.append(QDir(root).filePath(
            QStringLiteral("applications/mimeapps.list")));
    for (const QString& f : files) {
        const QStringList ids = splitList(readSection(
            f, QStringLiteral("Default Applications")).value(mime));
        if (!ids.isEmpty()) return ids.first();
    }
    return {};
}

QStringList tokeniseExec(const QString& exec) {
    QStringList tokens;
    QString cur;
    bool inQuote = false, hasCur = false;
    for (int i = 0; i < exec.size(); ++i) {
        const QChar c = exec.at(i);
        if (c == QLatin1Char('\\') && i + 1 < exec.size()) {
            cur += exec.at(++i); hasCur = true;
        } else if (c == QLatin1Char('"')) {
            inQuote = !inQuote; hasCur = true;
        } else if (!inQuote && c.isSpace()) {
            if (hasCur) { tokens.append(cur); cur.clear(); hasCur = false; }
        } else { cur += c; hasCur = true; }
    }
    if (hasCur) tokens.append(cur);
    return tokens;
}

// Expand Exec for one invocation. `args` are local paths when
// argsAreUrls is false (%u becomes file://), URLs otherwise
// (%f receives the URL string, as mailto handlers expect).
QStringList expandExec(const App& app, const QStringList& args,
                       bool argsAreUrls) {
    QStringList urls, files;
    for (const QString& a : args) {
        if (argsAreUrls) { urls.append(a); files.append(a); }
        else {
            files.append(a);
            urls.append(QUrl::fromLocalFile(
                QFileInfo(a).absoluteFilePath()).toString(QUrl::FullyEncoded));
        }
    }
    QStringList argv;
    bool sawCode = false;
    for (const QString& token : tokeniseExec(app.exec)) {
        if (token == QStringLiteral("%i")) {
            if (!app.icon.isEmpty())
                argv += {QStringLiteral("--icon"), app.icon};
            continue;
        }
        if (args.isEmpty() && (token == QStringLiteral("%f")
                               || token == QStringLiteral("%u"))) {
            sawCode = true; continue;
        }
        if (token == QStringLiteral("%F") || token == QStringLiteral("%U")) {
            sawCode = true;
            argv += token == QStringLiteral("%F") ? files : urls;
            continue;
        }
        QString out;
        bool drop = false;
        for (int i = 0; i < token.size(); ++i) {
            if (token.at(i) == QLatin1Char('%') && i + 1 < token.size()) {
                const QChar code = token.at(++i);
                switch (code.unicode()) {
                case 'f': sawCode = true; out += files.value(0); break;
                case 'u': sawCode = true; out += urls.value(0); break;
                case 'F': sawCode = true; out += files.value(0); break;
                case 'U': sawCode = true; out += urls.value(0); break;
                case 'c': out += app.name; break;
                case 'k': out += app.desktopPath; break;
                case '%': out += QLatin1Char('%'); break;
                case 'd': case 'D': case 'n': case 'N':
                case 'v': case 'm': case 'i':
                    if (token.size() == 2) drop = true;
                    break;
                default: out += QLatin1Char('%'); out += code; break;
                }
            } else out += token.at(i);
        }
        if (!drop) argv.append(out);
    }
    if (!sawCode) argv += args;
    return argv;
}

QString shareText(const QString& kind, const QStringList& paths,
                  const QString& text, const QString& url,
                  const QString& title) {
    QStringList parts;
    if (!title.trimmed().isEmpty()) parts.append(title.trimmed());
    if (!text.trimmed().isEmpty()) parts.append(text.trimmed());
    if (!url.trimmed().isEmpty() && !parts.contains(url.trimmed()))
        parts.append(url.trimmed());
    if (kind == QStringLiteral("files"))
        for (const QString& p : paths)
            parts.append(QFileInfo(p).fileName());
    return parts.join(QStringLiteral("\n"));
}

} // namespace

QVariantList GlassShare::targetsFor(const QString& kind,
                                    const QStringList& paths,
                                    const QString& text,
                                    const QString& url,
                                    const QString& sourceAppId) const {
    const bool isFiles = kind == QStringLiteral("files") && !paths.isEmpty();
    const bool isUrl = kind == QStringLiteral("url") && !url.trimmed().isEmpty();
    const bool isText = kind == QStringLiteral("text") && !text.trimmed().isEmpty();
    if (!isFiles && !isUrl && !isText) return {};
    const QStringList chain = isFiles ? mimeChainForFiles(paths)
                              : isText ? QStringList{QStringLiteral("text/plain")}
                                       : QStringList{};
    const QString scheme = isUrl
        ? QUrl(url.trimmed()).scheme().toLower() : QString();
    const bool htmlFile = isFiles && chain.contains(QStringLiteral("text/html"));
    const QString mailDefault = defaultFor(QStringLiteral("x-scheme-handler/mailto"));
    const QString webDefault = defaultFor(QStringLiteral("x-scheme-handler/https"));
    const QString mimeDefault = isFiles && !chain.isEmpty()
        ? defaultFor(chain.first()) : QString();

    struct Row { App app; QString kind; int rank; };
    QList<Row> rows;
    for (const App& app : scanApps()) {
        if (app.id == sourceAppId) continue; // never share to yourself
        // System furniture is not a share destination.
        if (hasCategory(app, QStringLiteral("Settings"))) continue;
        const QString lowerId = app.id.toLower();
        if (lowerId.contains(QStringLiteral("installer"))
            || lowerId.contains(QStringLiteral("screenshot"))) continue;
        const QString k = kindOf(app);
        bool applicable = false;
        int rank = 50;
        if (k == QStringLiteral("messaging")) {
            applicable = true; rank = 10;
        } else if (k == QStringLiteral("mail")) {
            applicable = true; rank = 20;
            if (app.id == mailDefault) rank = 19;
        } else if (k == QStringLiteral("browser")) {
            applicable = isUrl || htmlFile; rank = 30;
            if (app.id == webDefault) rank = 29;
        } else if (k == QStringLiteral("files")) {
            applicable = isFiles; rank = 35;
        } else if (isFiles || isText) {
            applicable = declaresPayloadMime(app, chain);
            rank = execHasCode(app, QStringLiteral("fFuU")) ? 40 : 45;
            if (app.id == mimeDefault) rank = 39;
        } else if (isUrl && !scheme.isEmpty()) {
            applicable = declares(app, QStringLiteral("x-scheme-handler/") + scheme);
            rank = 40;
        }
        if (applicable) rows.append({app, k, rank});
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const Row& a, const Row& b) { return a.rank < b.rank; });
    // Cap the mime-handler tail so the sheet stays a sheet;
    // messaging/mail/browser/files rows are never capped away.
    QVariantList out;
    int appRows = 0;
    for (const Row& r : rows) {
        if (r.kind == QStringLiteral("app") && ++appRows > 8) continue;
        if (out.size() >= 14) break;
        QVariantMap m;
        m[QStringLiteral("id")] = r.app.id;
        // Security batch811: the .desktop Name goes to the
        // share popover verbatim; GlassSharePopover renders
        // label/detail/title as PlainText, never markup.
        m[QStringLiteral("label")] = r.app.name;
        m[QStringLiteral("icon")] = r.kind == QStringLiteral("mail")
                ? QStringLiteral("mail")
            : r.kind == QStringLiteral("messaging")
                ? QStringLiteral("nearby")
            : r.kind == QStringLiteral("browser")
                ? QStringLiteral("globe")
            : r.kind == QStringLiteral("files")
                ? QStringLiteral("folder") : QStringLiteral("app-window");
        m[QStringLiteral("iconUrl")] = iconUrlFor(r.app);
        m[QStringLiteral("kind")] = r.kind;
        m[QStringLiteral("detail")] = r.kind == QStringLiteral("messaging")
                ? tr("Message")
            : r.kind == QStringLiteral("mail") ? tr("Mail")
            : r.kind == QStringLiteral("browser") ? tr("Browser")
            : r.kind == QStringLiteral("files") ? tr("Show in folder")
                                                 : tr("Open with");
        out.append(m);
    }
    return out;
}

bool GlassShare::copyText(const QString& text) const {
    if (!qGuiApp || !qGuiApp->clipboard()) return false;
    qGuiApp->clipboard()->setText(text);
    return true;
}

QVariantMap GlassShare::shareTo(const QString& appId, const QString& kind,
                                const QStringList& paths,
                                const QString& text, const QString& url,
                                const QString& title) const {
    App app;
    for (const App& a : scanApps())
        if (a.id == appId) { app = a; break; }
    if (app.id.isEmpty())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("message"),
                 tr("That app is no longer installed.")}};
    const QString k = kindOf(app);
    const QString body = shareText(kind, paths, text, url, title);
    QStringList args;
    bool argsAreUrls = false;
    bool perFile = false;
    QString note;
    if (k == QStringLiteral("mail")) {
        QString subject = title.trimmed();
        if (subject.isEmpty() && !paths.isEmpty())
            subject = QFileInfo(paths.first()).fileName()
                + (paths.size() > 1
                       ? tr(" and %1 more").arg(paths.size() - 1) : QString());
        if (subject.isEmpty()) subject = tr("Shared with you");
        QString mailBody = body;
        if (kind == QStringLiteral("files"))
            for (const QString& p : paths)
                mailBody += QStringLiteral("\n") + tr("Attachment: %1").arg(p);
        const QString mailto = QStringLiteral("mailto:?subject=%1&body=%2")
            .arg(QString::fromUtf8(QUrl::toPercentEncoding(subject)),
                 QString::fromUtf8(QUrl::toPercentEncoding(mailBody)));
        if (execHasCode(app, QStringLiteral("uU")) || !execHasCode(app, QStringLiteral("fF"))) {
            args = {mailto}; argsAreUrls = true;
        } else {
            args = paths; // handler wants the files themselves
        }
        note = tr("Opening %1…").arg(app.name);
    } else if (k == QStringLiteral("messaging")) {
        const QString key = messengerKey(app);
        if (kind == QStringLiteral("files")
            && execHasCode(app, QStringLiteral("fF"))) {
            args = paths; perFile = !execHasCode(app, QStringLiteral("F"));
        } else if (key == QStringLiteral("whatsapp")) {
            args = {QStringLiteral("https://wa.me/?text=")
                    + QString::fromUtf8(QUrl::toPercentEncoding(body))};
            argsAreUrls = true;
            if (kind == QStringLiteral("files"))
                note = tr("Opening %1 — attach the file there.").arg(app.name);
        } else if (key == QStringLiteral("telegram")) {
            args = {QStringLiteral("tg://msg?text=")
                    + QString::fromUtf8(QUrl::toPercentEncoding(body))};
            argsAreUrls = true;
            if (kind == QStringLiteral("files"))
                note = tr("Opening %1 — attach the file there.").arg(app.name);
        } else {
            args = {body};
        }
        if (note.isEmpty()) note = tr("Opening %1…").arg(app.name);
    } else if (k == QStringLiteral("browser")) {
        if (kind == QStringLiteral("url")) { args = {url.trimmed()}; argsAreUrls = true; }
        else args = paths.mid(0, 1);
        note = tr("Opening %1…").arg(app.name);
    } else if (k == QStringLiteral("files")) {
        args = paths.isEmpty() ? QStringList{}
            : QStringList{QFileInfo(paths.first()).absolutePath()};
        note = tr("Showing in %1…").arg(app.name);
    } else {
        if (kind == QStringLiteral("files")) {
            args = paths; perFile = !execHasCode(app, QStringLiteral("F"));
        } else if (kind == QStringLiteral("url")) {
            args = {url.trimmed()}; argsAreUrls = true;
        } else {
            args = {text};
        }
        note = tr("Opening %1…").arg(app.name);
    }
    const QList<QStringList> invocations = perFile && args.size() > 1
        ? [&] { QList<QStringList> one;
                for (const QString& a : args) one.append({a});
                return one; }()
        : QList<QStringList>{args};
    for (const QStringList& one : invocations) {
        QStringList argv = expandExec(app, one, argsAreUrls);
        if (argv.isEmpty())
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("message"),
                     tr("%1 has no command to run.").arg(app.name)}};
        QProcess proc;
        proc.setProgram(argv.takeFirst());
        proc.setArguments(argv);
        if (!app.workingDir.isEmpty() && QFileInfo(app.workingDir).isDir())
            proc.setWorkingDirectory(app.workingDir);
        // Security batch361: only LD_PRELOAD/LD_AUDIT were
        // stripped, so BASH_ENV/QT_PLUGIN_PATH/PYTHONPATH and a
        // shadow-first PATH rode into the launched share
        // target (often a first-party glass-* app). Same scrub
        // list + pinned trusted PATH as the Files trusted
        // launches (batch74); session env otherwise kept.
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const QString& key : env.keys())
            if (key.startsWith(QStringLiteral("LD_"))
                || key.startsWith(QStringLiteral("DYLD_")))
                env.remove(key);
        for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                                "BASHOPTS", "IFS", "CDPATH",
                                "PYTHONPATH", "PYTHONHOME",
                                "PYTHONSTARTUP", "PERL5LIB",
                                "PERL5OPT", "RUBYLIB", "RUBYOPT",
                                "NODE_OPTIONS", "GIT_SSH",
                                "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                                "SSH_ASKPASS", "GLIBC_TUNABLES",
                                "OPENSSL_CONF", "OPENSSL_MODULES",
                                "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                                "GTK_MODULES", "GTK_PATH",
                                "GST_PLUGIN_PATH",
                                "GST_PLUGIN_SYSTEM_PATH",
                                "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                                "GCONV_PATH", "LOCPATH",
                                "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                                "VK_LAYER_PATH", "FONTCONFIG_FILE",
                                "FONTCONFIG_PATH", "SSL_CERT_FILE",
                                "SSL_CERT_DIR", "QT_PLUGIN_PATH",
                                "QML_IMPORT_PATH", "QML2_IMPORT_PATH",
                                "QT_QPA_PLATFORM_PLUGIN_PATH"})
            env.remove(QLatin1String(key));
        env.insert(QStringLiteral("PATH"), QStringLiteral(
            "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
            "/sbin:/bin"));
        proc.setProcessEnvironment(env);
        if (!proc.startDetached())
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("message"),
                     tr("Could not start %1: %2")
                         .arg(app.name, proc.errorString())}};
    }
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("message"), note}};
}
