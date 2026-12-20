#include "appmap.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <algorithm>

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

QString programBase(const QString& exec) {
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
    QString base = programBase(exec);
    if (base.isEmpty() && !tryExec.isEmpty())
        base = QFileInfo(tryExec).fileName();
    if (base.isEmpty()) return false;
    if (execBase) *execBase = base;
    if (info) {
        info->appName = name;
        info->iconName = icon;
        info->iconPath.clear();
        info->isApp = true;
    }
    return true;
}

QString exeBaseName(const QString& exeTarget,
                    const QStringList& cmdline,
                    const QString& comm) {
    QString target = exeTarget;
    const QString deleted = QStringLiteral(" (deleted)");
    if (target.endsWith(deleted))
        target.chop(deleted.size());
    QString base = QFileInfo(target).fileName();
    if (base.isEmpty() && !cmdline.isEmpty())
        base = QFileInfo(cmdline.first()).fileName();
    if (isInterpreter(base)) {
        // python3 /path/to/tool.py -> tool.py; -c/-m keep the
        // interpreter name (no program file to name honestly).
        for (int i = 1; i < cmdline.size(); i++) {
            const QString arg = cmdline[i];
            // -c code / -m module: the next token is code, not a
            // program file — naming the row after it would lie.
            if (arg == QStringLiteral("-c")
                || arg == QStringLiteral("-m"))
                break;
            if (arg.startsWith(QLatin1Char('-'))) continue;
            const QString script = QFileInfo(arg).fileName();
            if (!script.isEmpty()) return script;
            break;
        }
    }
    if (base.isEmpty()) base = comm;
    return base;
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
    QStringList ordered;
    for (const QString& d : dataDirs)
        if (d != userDir) ordered << d;
    if (dataDirs.contains(userDir)) ordered << userDir;
    QStringList appDirs, iconDirs;
    for (const QString& d : ordered) {
        appDirs << d + QStringLiteral("/applications");
        iconDirs << d + QStringLiteral("/icons");
    }
    iconDirs << QStringLiteral("/usr/share/pixmaps");
    m_iconDirs = iconDirs;
    scan(appDirs);
}

AppMap::AppMap(const QStringList& applicationDirs,
               const QStringList& iconDirs)
    : m_iconDirs(iconDirs) {
    scan(applicationDirs);
}

void AppMap::scan(const QStringList& applicationDirs) {
    for (const QString& dirPath : applicationDirs) {
        QDir dir(dirPath);
        if (!dir.exists()) continue;
        const QStringList files = dir.entryList(
            {QStringLiteral("*.desktop")}, QDir::Files);
        for (const QString& file : files) {
            QFile f(dir.filePath(file));
            if (!f.open(QIODevice::ReadOnly)) continue;
            QString base;
            AppInfo info;
            if (!parseDesktopEntry(f.readAll(), &base, &info))
                continue;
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

AppInfo AppMap::lookup(const QString& exeBase) const {
    auto it = m_byExec.find(exeBase);
    if (it == m_byExec.end()) return AppInfo{};
    AppInfo info = *it;
    info.iconPath = resolveIcon(info.iconName);
    return info;
}

} // namespace monitorapp
