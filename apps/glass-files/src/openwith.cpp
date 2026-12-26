#include "openwith.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

namespace OpenWith {
namespace {

QStringList splitList(const QString& value) {
    QStringList out;
    for (const QString& part : value.split(QLatin1Char(';')))
        if (!part.trimmed().isEmpty()) out.append(part.trimmed());
    return out;
}

// Desktop Entry string escapes (Name/Comment/Icon/Path values).
QString unescapeValue(QString v) {
    v.replace(QStringLiteral("\\\\"), QStringLiteral("\x01"));
    v.replace(QStringLiteral("\\s"), QStringLiteral(" "));
    v.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    v.replace(QStringLiteral("\\t"), QStringLiteral("\t"));
    v.replace(QStringLiteral("\\r"), QStringLiteral("\r"));
    v.replace(QStringLiteral("\x01"), QStringLiteral("\\"));
    return v;
}

// Minimal INI reader for one section: key -> value, last wins.
// QSettings' IniFormat would mangle ';' lists and '%' codes.
QHash<QString, QString> readSection(const QString& path,
                                    const QString& section) {
    QHash<QString, QString> kv;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return kv;
    bool inSection = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        if (line.startsWith(QLatin1Char('['))) {
            inSection = line == QLatin1Char('[') + section + QLatin1Char(']');
            continue;
        }
        if (!inSection) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0) kv.insert(line.left(eq).trimmed(),
                              line.mid(eq + 1).trimmed());
    }
    return kv;
}

QString localised(const QHash<QString, QString>& kv, const QString& key) {
    const QString locale = QLocale::system().name(); // e.g. en_US
    const QString lang = locale.section(QLatin1Char('_'), 0, 0);
    for (const QString& k : {key + QLatin1Char('[') + locale + QLatin1Char(']'),
                             key + QLatin1Char('[') + lang + QLatin1Char(']'),
                             key})
        if (kv.contains(k)) return unescapeValue(kv.value(k));
    return {};
}

bool desktopMatches(const QStringList& list) {
    const QStringList current =
        qEnvironmentVariable("XDG_CURRENT_DESKTOP")
            .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString& want : list)
        for (const QString& have : current)
            if (want.compare(have, Qt::CaseInsensitive) == 0) return true;
    return false;
}

// Parse one .desktop file. Returns false when it is not a
// launchable application for this desktop; *hidden reports the
// Hidden=true shadow case (still claims its id).
bool parseDesktop(const QString& path, const QString& id, App* app,
                  bool* hidden, bool explicitFile = false) {
    *hidden = false;
    const auto kv = readSection(path, QStringLiteral("Desktop Entry"));
    if (kv.isEmpty()) return false;
    if (!explicitFile && kv.value(QStringLiteral("Hidden")).compare(
            QStringLiteral("true"), Qt::CaseInsensitive) == 0) {
        *hidden = true;
        return false;
    }
    const QString type = kv.value(QStringLiteral("Type"));
    if (!type.isEmpty() && type != QStringLiteral("Application")
        && !(explicitFile && type == QStringLiteral("Link")))
        return false;
    // NoDisplay does NOT disqualify a handler (freedesktop
    // spec: it only hides the entry from menus). The system
    // Preview viewer is NoDisplay and must remain the default
    // for documents; allApps() keeps it out of app lists.
    app->noDisplay = kv.value(QStringLiteral("NoDisplay")).compare(
                         QStringLiteral("true"),
                         Qt::CaseInsensitive) == 0;
    const QStringList only = splitList(kv.value(QStringLiteral("OnlyShowIn")));
    if (!explicitFile && !only.isEmpty() && !desktopMatches(only))
        return false;
    const QStringList notIn = splitList(kv.value(QStringLiteral("NotShowIn")));
    if (!explicitFile && !notIn.isEmpty() && desktopMatches(notIn))
        return false;
    const QString tryExec = kv.value(QStringLiteral("TryExec"));
    if (!explicitFile && !tryExec.isEmpty()) {
        const bool ok = tryExec.contains(QLatin1Char('/'))
            ? QFileInfo(tryExec).isExecutable()
            : !QStandardPaths::findExecutable(tryExec).isEmpty();
        if (!ok) return false;
    }
    app->id = id;
    app->name = localised(kv, QStringLiteral("Name"));
    app->comment = localised(kv, QStringLiteral("Comment"));
    app->icon = unescapeValue(kv.value(QStringLiteral("Icon")));
    app->exec = kv.value(QStringLiteral("Exec"));
    app->url = kv.value(QStringLiteral("URL"));
    app->desktopPath = path;
    app->workingDir = unescapeValue(kv.value(QStringLiteral("Path")));
    app->terminal = kv.value(QStringLiteral("Terminal")).compare(
                        QStringLiteral("true"), Qt::CaseInsensitive) == 0;
    app->mimeTypes = splitList(kv.value(QStringLiteral("MimeType")));
    for (QString& m : app->mimeTypes) m = m.toLower();
    // DBusActivatable-only entries have no Exec to launch; without
    // a D-Bus activation path here they would be dead buttons.
    // An explicit Type=Link file launches its URL instead.
    return !app->name.isEmpty()
        && (!app->exec.isEmpty()
            || (explicitFile && !app->url.isEmpty()));
}

QList<App> scanApps(const Roots& roots) {
    QList<App> apps;
    QSet<QString> seen; // desktop ids already claimed (shadowing)
    for (const QString& dataDir : roots.dataDirs) {
        const QString base = QDir(dataDir).filePath(QStringLiteral("applications"));
        QDirIterator it(base, {QStringLiteral("*.desktop")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            // Desktop id: path relative to applications/, '/' -> '-'.
            QString id = QDir(base).relativeFilePath(path);
            id.replace(QLatin1Char('/'), QLatin1Char('-'));
            if (seen.contains(id)) continue;
            seen.insert(id);
            App app;
            bool hidden = false;
            if (parseDesktop(path, id, &app, &hidden)) apps.append(app);
        }
    }
    std::sort(apps.begin(), apps.end(), [](const App& a, const App& b) {
        const int c = a.name.compare(b.name, Qt::CaseInsensitive);
        return c != 0 ? c < 0 : a.id < b.id;
    });
    return apps;
}

// mimeapps.list files in priority order (MIME Apps spec, incl.
// the legacy applications/ locations).
QStringList mimeappsFiles(const Roots& roots) {
    QStringList files;
    files.append(QDir(roots.configHome).filePath(QStringLiteral("mimeapps.list")));
    for (const QString& d : roots.configDirs)
        files.append(QDir(d).filePath(QStringLiteral("mimeapps.list")));
    for (const QString& d : roots.dataDirs)
        files.append(QDir(d).filePath(QStringLiteral("applications/mimeapps.list")));
    return files;
}

struct Associations {
    QStringList defaults; // in priority order, first installed wins
    QStringList added;    // union, file order
    QSet<QString> removed;
};

Associations associationsFor(const QStringList& chain, const Roots& roots) {
    Associations out;
    const QStringList files = mimeappsFiles(roots);
    // Default: exact mime first, then parents; within one mime,
    // the highest-priority file that names a default wins the slot
    // (later files only fill in if that app is not installed).
    for (const QString& mime : chain)
        for (const QString& file : files)
            out.defaults += splitList(readSection(
                file, QStringLiteral("Default Applications")).value(mime));
    for (const QString& mime : chain)
        for (const QString& file : files) {
            for (const QString& id : splitList(readSection(
                     file, QStringLiteral("Added Associations")).value(mime)))
                if (!out.added.contains(id)) out.added.append(id);
            for (const QString& id : splitList(readSection(
                     file, QStringLiteral("Removed Associations")).value(mime)))
                out.removed.insert(id);
        }
    return out;
}

bool declaresMime(const App& app, const QString& mime,
                  const QStringList& chain) {
    const QString typePart = mime.section(QLatin1Char('/'), 0, 0);
    for (const QString& declared : app.mimeTypes) {
        if (chain.contains(declared)) return true;
        if (declared == QStringLiteral("*/*")) return true;
        if (declared.endsWith(QStringLiteral("/*"))
            && declared.section(QLatin1Char('/'), 0, 0) == typePart)
            return true;
    }
    return false;
}

// Exec tokeniser: double quotes group, backslash escapes the next
// character (inside quotes only " ` $ \ are escapable per spec;
// being lenient outside quotes matches real-world .desktop files).
QStringList tokeniseExec(const QString& exec) {
    QStringList tokens;
    QString cur;
    bool inQuote = false, hasCur = false;
    for (int i = 0; i < exec.size(); ++i) {
        const QChar c = exec.at(i);
        if (c == QLatin1Char('\\') && i + 1 < exec.size()) {
            cur += exec.at(++i);
            hasCur = true;
        } else if (c == QLatin1Char('"')) {
            inQuote = !inQuote;
            hasCur = true;
        } else if (!inQuote && c.isSpace()) {
            if (hasCur) { tokens.append(cur); cur.clear(); hasCur = false; }
        } else {
            cur += c;
            hasCur = true;
        }
    }
    if (hasCur) tokens.append(cur);
    return tokens;
}

bool hasCode(const QString& exec, const QString& codes) {
    for (int i = 0; i + 1 < exec.size(); ++i)
        if (exec.at(i) == QLatin1Char('%')
            && codes.contains(exec.at(i + 1)))
            return true;
    return false;
}

} // namespace

Roots systemRoots() {
    Roots r;
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    r.dataDirs.append(dataHome);
    const QString dataDirs = qEnvironmentVariable(
        "XDG_DATA_DIRS", QStringLiteral("/usr/local/share:/usr/share"));
    r.dataDirs += dataDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    r.configHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (r.configHome.isEmpty())
        r.configHome = QDir::homePath() + QStringLiteral("/.config");
    const QString configDirs = qEnvironmentVariable(
        "XDG_CONFIG_DIRS", QStringLiteral("/etc/xdg"));
    r.configDirs = configDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    return r;
}

namespace {
// Full scan including NoDisplay handlers (appsFor/findApp);
// allApps() below is the listable subset.
QList<App> scanCached(const Roots& roots) {
    // Cache: scanning /usr/share/applications on every inspector
    // refresh is wasteful; invalidate when any applications dir
    // changes (install/uninstall) or the roots differ (harness).
    static QString cacheKey;
    static QList<qint64> cacheStamps;
    static QList<App> cache;
    const QString key = roots.dataDirs.join(QLatin1Char(':'));
    QList<qint64> stamps;
    for (const QString& d : roots.dataDirs)
        stamps.append(QFileInfo(QDir(d).filePath(
                          QStringLiteral("applications")))
                          .lastModified().toMSecsSinceEpoch());
    if (key != cacheKey || stamps != cacheStamps) {
        cache = scanApps(roots);
        cacheKey = key;
        cacheStamps = stamps;
    }
    return cache;
}
} // namespace

QList<App> allApps(const Roots& roots) {
    QList<App> out;
    for (const App& app : scanCached(roots))
        if (!app.noDisplay) out.append(app);
    return out;
}

QList<App> appsFor(const QString& mime, const QStringList& chain,
                   const Roots& roots) {
    const Associations assoc = associationsFor(chain, roots);
    QList<App> matches;
    for (App app : scanCached(roots)) {
        if (assoc.removed.contains(app.id)) continue;
        if (!declaresMime(app, mime, chain)) continue;
        matches.append(app);
    }
    // Default = first named default that is installed and matches.
    QString defaultId;
    for (const QString& id : assoc.defaults) {
        bool found = false;
        for (const App& a : matches) found = found || a.id == id;
        if (found) { defaultId = id; break; }
    }
    for (App& a : matches) a.isDefault = a.id == defaultId;
    std::stable_sort(matches.begin(), matches.end(),
                     [&](const App& a, const App& b) {
        if (a.isDefault != b.isDefault) return a.isDefault;
        const int ia = assoc.added.indexOf(a.id);
        const int ib = assoc.added.indexOf(b.id);
        if ((ia >= 0) != (ib >= 0)) return ia >= 0;
        if (ia >= 0 && ia != ib) return ia < ib;
        return false; // keep name order from allApps
    });
    return matches;
}

App findApp(const QString& id, const Roots& roots) {
    for (const App& a : scanCached(roots))
        if (a.id == id) return a;
    return {};
}

App appForDesktopFile(const QString& path) {
    App app;
    bool hidden = false;
    if (!parseDesktop(path, QFileInfo(path).fileName(), &app, &hidden,
                      /*explicitFile=*/true))
        return {};
    return app;
}

bool desktopFileTrusted(const QString& path, const Roots& roots) {
    const QFileInfo fi(path);
    if (!fi.isFile()) return false;
    if (fi.isExecutable()) return true;
    // Installed launchers: canonical containment, so a symlink
    // planted in an applications dir pointing back out to a
    // downloaded file does not inherit the trust.
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty()) return false;
    for (const QString& dataDir : roots.dataDirs) {
        const QString base = QFileInfo(
            QDir(dataDir).filePath(QStringLiteral("applications")))
            .canonicalFilePath();
        if (!base.isEmpty()
            && canon.startsWith(base + QLatin1Char('/')))
            return true;
    }
    return false;
}

bool execIsMulti(const App& app) {
    return !hasCode(app.exec, QStringLiteral("fu"));
}

QStringList expandExec(const App& app, const QStringList& files) {
    QStringList urls;
    for (const QString& f : files)
        urls.append(QUrl::fromLocalFile(QFileInfo(f).absoluteFilePath())
                        .toString(QUrl::FullyEncoded));
    QStringList argv;
    bool sawFileCode = false;
    for (const QString& token : tokeniseExec(app.exec)) {
        if (token == QStringLiteral("%i")) {
            if (!app.icon.isEmpty()) argv += {QStringLiteral("--icon"), app.icon};
            continue;
        }
        // Launching the app itself (no file): a bare %f/%u token
        // must vanish, not become an empty-string argument the
        // app then tries to open as a filename.
        if (files.isEmpty() && (token == QStringLiteral("%f")
                                || token == QStringLiteral("%u"))) {
            sawFileCode = true;
            continue;
        }
        if (token == QStringLiteral("%F") || token == QStringLiteral("%U")) {
            sawFileCode = true;
            argv += token == QStringLiteral("%F") ? files : urls;
            continue;
        }
        // Embedded codes (%f, %u, %c, %k, %%, deprecated) splice
        // into the token; a token that is only a deprecated code
        // disappears entirely.
        QString out;
        bool drop = false;
        for (int i = 0; i < token.size(); ++i) {
            if (token.at(i) == QLatin1Char('%') && i + 1 < token.size()) {
                const QChar code = token.at(++i);
                switch (code.unicode()) {
                case 'f': sawFileCode = true;
                          out += files.value(0); break;
                case 'u': sawFileCode = true;
                          out += urls.value(0); break;
                case 'F': sawFileCode = true; // embedded: first only
                          out += files.value(0); break;
                case 'U': sawFileCode = true;
                          out += urls.value(0); break;
                case 'c': out += app.name; break;
                case 'k': out += app.desktopPath; break;
                case '%': out += QLatin1Char('%'); break;
                case 'd': case 'D': case 'n': case 'N':
                case 'v': case 'm': case 'i':
                    if (token.size() == 2) drop = true;
                    break;
                default: out += QLatin1Char('%'); out += code; break;
                }
            } else {
                out += token.at(i);
            }
        }
        if (!drop) argv.append(out);
    }
    if (!sawFileCode) argv += files;
    return argv;
}

bool setDefault(const QString& mime, const QString& appId,
                const Roots& roots, QString* error) {
    const QString path =
        QDir(roots.configHome).filePath(QStringLiteral("mimeapps.list"));
    if (!QDir().mkpath(roots.configHome)) {
        if (error) *error = QStringLiteral("Could not create %1")
                                .arg(roots.configHome);
        return false;
    }
    QStringList lines;
    QFile existing(path);
    if (existing.exists()) {
        if (!existing.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (error) *error = existing.errorString();
            return false;
        }
        lines = QString::fromUtf8(existing.readAll())
                    .split(QLatin1Char('\n'));
        while (!lines.isEmpty() && lines.last().isEmpty())
            lines.removeLast();
    }
    // Rewrite one key inside one section, preserving every other
    // line verbatim; append the section when it does not exist.
    auto setKey = [&](const QString& section, const QString& key,
                      const QString& value) {
        const QString header = QLatin1Char('[') + section + QLatin1Char(']');
        int sectionAt = -1, keyAt = -1, insertAt = -1;
        for (int i = 0; i < lines.size(); ++i) {
            const QString t = lines.at(i).trimmed();
            if (t.startsWith(QLatin1Char('['))) {
                if (sectionAt >= 0 && insertAt < 0) insertAt = i;
                if (t == header) sectionAt = i;
                continue;
            }
            if (sectionAt >= 0 && insertAt < 0) {
                const int eq = t.indexOf(QLatin1Char('='));
                if (eq > 0 && t.left(eq).trimmed() == key) keyAt = i;
            }
        }
        const QString line = key + QLatin1Char('=') + value;
        if (keyAt >= 0) lines[keyAt] = line;
        else if (sectionAt >= 0)
            lines.insert(insertAt >= 0 ? insertAt : lines.size(), line);
        else lines += {header, line};
    };
    setKey(QStringLiteral("Default Applications"), mime,
           appId + QLatin1Char(';'));
    // Keep [Added Associations] in step (xdg-mime behaviour):
    // the default is also an associated app, listed first.
    QStringList added = splitList(readSection(
        path, QStringLiteral("Added Associations")).value(mime));
    added.removeAll(appId);
    added.prepend(appId);
    setKey(QStringLiteral("Added Associations"), mime,
           added.join(QLatin1Char(';')) + QLatin1Char(';'));
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = out.errorString();
        return false;
    }
    out.write((lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    if (!out.commit()) {
        if (error) *error = out.errorString();
        return false;
    }
    return true;
}

} // namespace OpenWith
