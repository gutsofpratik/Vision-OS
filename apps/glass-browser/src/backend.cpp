#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QUrl>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QJsonArray loadArray(const QString& name) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(f.readAll(), &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return doc.array();
}
QString newId(); // defined below saveList
// Stored-state normalisation (backend batch338): loadList used to
// hand the raw JSON array to QML, so drifted entries (non-object,
// missing/blank/wrong-typed url or title, duplicate or non-string
// ids) showed as blank rows, Remove deleted the first row sharing
// a duplicated id instead of the clicked one, history ignored the
// 200 cap openInput enforces, and the next persist() wrote every
// invented row back canonically. Only rows the app itself could
// have written load now: object with a non-empty string url
// (trimmed); title/input fall back to the url like addBookmark;
// ids are regenerated when missing, wrong-typed or duplicated so
// removeBookmark always hits the exact row.
constexpr int kMaxBookmarks = 10000;
constexpr int kMaxHistory = 200;
QString storedId(const QJsonObject& obj, QSet<QString>& seen) {
    QString id = obj.value(QStringLiteral("id")).toString().trimmed();
    if (id.isEmpty() || seen.contains(id)) id = newId();
    seen.insert(id);
    return id;
}
QString storedText(const QJsonObject& obj, const QString& key) {
    const QJsonValue v = obj.value(key);
    return v.isString() ? v.toString().trimmed() : QString();
}
QVariantList loadBookmarks() {
    QVariantList out;
    QSet<QString> seen;
    for (const QJsonValue& v : loadArray(QStringLiteral("bookmarks.json"))) {
        if (out.size() >= kMaxBookmarks) break;
        if (!v.isObject()) continue;
        const QJsonObject obj = v.toObject();
        const QString url = storedText(obj, QStringLiteral("url"));
        if (url.isEmpty()) continue;
        const QString title = storedText(obj, QStringLiteral("title"));
        out << QVariantMap{{QStringLiteral("id"), storedId(obj, seen)},
            {QStringLiteral("title"), title.isEmpty() ? url : title},
            {QStringLiteral("url"), url}};
    }
    return out;
}
QVariantList loadHistory() {
    QVariantList out;
    QSet<QString> seen;
    for (const QJsonValue& v : loadArray(QStringLiteral("history.json"))) {
        if (out.size() >= kMaxHistory) break;
        if (!v.isObject()) continue;
        const QJsonObject obj = v.toObject();
        const QString url = storedText(obj, QStringLiteral("url"));
        if (url.isEmpty()) continue;
        const QString input = storedText(obj, QStringLiteral("input"));
        out << QVariantMap{{QStringLiteral("id"), storedId(obj, seen)},
            {QStringLiteral("input"), input.isEmpty() ? url : input},
            {QStringLiteral("url"), url},
            {QStringLiteral("when"),
             storedText(obj, QStringLiteral("when"))}};
    }
    return out;
}
bool saveList(const QString& name, const QVariantList& list) {
    // Security batch1045: history.json (visited/search
    // addresses with timestamps) and bookmarks.json (saved
    // titles/addresses) are private. A bare QFile
    // WriteOnly|Truncate follows a planted symlink at the
    // store path, overwriting its target outside AppData, and
    // lands default-umask (0644), readable by other local
    // accounts wherever the home directory is traversable;
    // Passwords, Notes, Messages (batch1025), Contacts
    // (batch1030), Calendar (batch1035) and Mail (batch1040)
    // already save 0600. Drop the link first, save atomically
    // via QSaveFile, and set owner-only permissions on the
    // open temp file so the renamed store is 0600 from birth
    // (a pre-existing loose store tightens on this save).
    const QString path = dataFile(name);
    if (QFileInfo(path).isSymLink()) QFile::remove(path);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// URL intake (security batch446): a scheme-handler launch hands
// this app an attacker-chosen URL argument, which was shown in
// the address field and persisted verbatim to history.json --
// embedded credentials (https://user:pass@host) stored in plain
// text, bidi-override/control chars spoofing the history list,
// a near-ARG_MAX URL bloating the store, and no 200-entry trim
// on this path so repeated launches grew history without bound.
// Bookmarks likewise stored any scheme (javascript:/data:) with
// credentials and spoofed titles. Only cleaned http/https/file
// addresses are kept now: no userinfo, no control/format chars,
// bounded length, real host for http(s), local file only.
constexpr int kMaxUrlChars = 8192;
QString stripSpoof(const QString& s) {
    QString out;
    out.reserve(s.size());
    for (QChar c : s)
        if (c.category() != QChar::Other_Control
            && c.category() != QChar::Other_Format)
            out += c;
    return out;
}
QString cleanIntakeUrl(const QString& raw) {
    const QString text = stripSpoof(raw.trimmed());
    if (text.isEmpty() || text.size() > kMaxUrlChars
        || text.contains(QLatin1Char(' ')))
        return QString();
    QUrl url(text, QUrl::StrictMode);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid()
        || (scheme != QStringLiteral("http")
            && scheme != QStringLiteral("https")
            && scheme != QStringLiteral("file")))
        return QString();
    if (scheme == QStringLiteral("file")) {
        const QString host = url.host().toLower();
        if (!host.isEmpty() && host != QStringLiteral("localhost"))
            return QString();
        if (url.path().isEmpty()) return QString();
    } else if (url.host().isEmpty()) {
        return QString();
    }
    url.setUserInfo(QString());
    const QString cleaned = url.toString(QUrl::FullyEncoded);
    return cleaned.size() <= kMaxUrlChars ? cleaned : QString();
}
// Backend batch878: a bare loopback address (localhost:5173,
// 127.0.0.1:8000, [::1]:8080 -- the local dev server just
// started) was normalised to https://, which the plain-http
// dev server cannot answer, and [::1] fell through to web
// search. Browsers open bare loopback hosts over http. Only a
// real loopback host qualifies: localhost / *.localhost, ::1,
// or an IPv4 literal in 127.0.0.0/8 -- lookalikes such as
// 127.evil.example and localhost.evil.example stay https, as
// does every other bare host, exactly as before.
bool isLoopbackHost(const QString& hostIn) {
    QString host = hostIn.toLower();
    if (host.endsWith(QLatin1Char('.'))) host.chop(1);
    if (host == QStringLiteral("localhost")
        || host.endsWith(QStringLiteral(".localhost"))
        || host == QStringLiteral("::1"))
        return true;
    const QStringList parts = host.split(QLatin1Char('.'));
    if (parts.size() != 4) return false;
    for (const QString& part : parts) {
        if (part.isEmpty() || part.size() > 3) return false;
        for (const QChar c : part)
            if (!c.isDigit()) return false;
        if (part.toInt() > 255) return false;
    }
    return parts.first() == QStringLiteral("127");
}
QString bareHostUrl(const QString& text) {
    if (text.isEmpty() || text.contains(QLatin1Char(' ')))
        return QString();
    QString authority = text.left(text.indexOf(
        QRegularExpression(QStringLiteral("[/?#]"))));
    const qsizetype at = authority.lastIndexOf(QLatin1Char('@'));
    if (at >= 0) authority = authority.mid(at + 1);
    QString host;
    if (authority.startsWith(QLatin1Char('['))) {
        const qsizetype close = authority.indexOf(QLatin1Char(']'));
        if (close < 0) return QString();
        host = authority.mid(1, close - 1);
    } else {
        host = authority.left(authority.indexOf(QLatin1Char(':')));
    }
    if (isLoopbackHost(host))
        return cleanIntakeUrl(QStringLiteral("http://") + text);
    if (text.contains(QLatin1Char('.'))
        || text.toLower().startsWith(QStringLiteral("localhost")))
        return cleanIntakeUrl(QStringLiteral("https://") + text);
    return QString();
}
QString cleanTitle(const QString& raw, const QString& fallback) {
    QString title = stripSpoof(raw).simplified();
    if (title.isEmpty()) title = fallback;
    return title.left(256);
}
// Backend batch718: a search URL is built to fit the cap, not
// encoded whole and then refused for exceeding it. The old
// path percent-encoded text.left(kMaxUrlChars) and handed the
// result to cleanIntakeUrl, whose cap then rejected it -- so
// any search whose encoding expands past 8192 chars (spaces,
// Hindi, emoji: a pasted paragraph, ~1000 Hindi chars) failed
// with "could not be opened" instead of searching a truncated
// query like every browser's address bar. Encode code point by
// code point (never splitting a surrogate pair) until the
// budget is full; the scan stops there, so a megabyte paste
// costs no more than the cap.
QString searchUrl(const QString& text) {
    const QString prefix =
        QStringLiteral("https://duckduckgo.com/?q=");
    QString encoded;
    encoded.reserve(kMaxUrlChars - prefix.size());
    for (int i = 0; i < text.size();) {
        int len = 1;
        if (text.at(i).isHighSurrogate() && i + 1 < text.size()
                && text.at(i + 1).isLowSurrogate())
            len = 2;
        const QString piece = QString::fromUtf8(
            QUrl::toPercentEncoding(text.mid(i, len)));
        if (prefix.size() + encoded.size() + piece.size()
                > kMaxUrlChars)
            break;
        encoded += piece;
        i += len;
    }
    return cleanIntakeUrl(prefix + encoded);
}
// Handler opens (security batch66): QDesktopServices openUrl
// handed the address to the user's chosen handler with the full
// inherited env, so LD_PRELOAD/BASH_ENV and a shadow-first PATH
// rode into that handler (often first-party glass-files/
// glass-browser). Trusted xdg-open (xdg-utils is a declared
// dependency) resolves the same mimeapps handler and spawns it
// scrubbed (batch58/65 route); absent/unstartable is the honest
// false, never an env-inheriting fallback. Temp fake only under
// explicit GLASS_BROWSER_TEST_HARNESS=1; a home shadow never is.
QProcessEnvironment scrubbedEnv() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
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
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
bool openUrlTrustedHandler(const QUrl& url) {
    QString exe;
    if (qEnvironmentVariable("GLASS_BROWSER_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(
            QStringLiteral("xdg-open"));
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (canon.startsWith(QStringLiteral("/tmp/"))
                || canon.startsWith(QStringLiteral("/var/tmp/"))
                || canon.startsWith(QStringLiteral("/dev/shm/")))
                exe = canon;
        }
    }
    if (exe.isEmpty())
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin",
                              "/bin"}) {
            const QString cand = QLatin1String(d)
                + QStringLiteral("/xdg-open");
            if (QFileInfo(cand).isExecutable()) { exe = cand; break; }
        }
    if (exe.isEmpty()) return false;
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(scrubbedEnv());
    return proc.startDetached();
}
} // namespace

BrowserBackend::BrowserBackend(QObject* parent) : QObject(parent) {
    m_bookmarks = loadBookmarks();
    m_history = loadHistory();
    const bool historyTrimmed = m_history.size() > kMaxHistory;
    while (m_history.size() > kMaxHistory) m_history.removeLast();
    // Share-sheet / x-scheme-handler intake: a URL argument is
    // shown in the address field and recorded in history. It is
    // NOT re-opened externally (that would loop back here when
    // this app is the default handler).
    for (const QString& arg : QCoreApplication::arguments().mid(1)) {
        const QString cleaned = cleanIntakeUrl(arg);
        if (!cleaned.isEmpty()) {
            m_initialUrl = cleaned;
            m_history.prepend(QVariantMap{
                {QStringLiteral("id"), newId()},
                {QStringLiteral("input"), cleaned},
                {QStringLiteral("url"), cleaned},
                {QStringLiteral("when"),
                 QDateTime::currentDateTime().toString(Qt::ISODate)}});
            while (m_history.size() > kMaxHistory) m_history.removeLast();
            persist();
            break;
        }
    }
    if (m_initialUrl.isEmpty() && historyTrimmed) persist();
}
void BrowserBackend::persist() {
    bool ok = saveList(QStringLiteral("bookmarks.json"), m_bookmarks)
           && saveList(QStringLiteral("history.json"), m_history);
    m_error = ok ? QString() : QStringLiteral("Could not write browser data in the app data folder.");
    emit changed();
}
// batch617 F1/F7: one normalisation for Go, Share and Bookmark,
// so what is shared/bookmarked is exactly what Go would open
// (bare host -> https/http-loopback, else DuckDuckGo search).
QString BrowserBackend::normalizeInput(const QString& input) const {
    const QString text = stripSpoof(input.trimmed());
    if (text.isEmpty()) return QString();
    const QString lower = text.toLower();
    if (lower.startsWith(QStringLiteral("http://"))
        || lower.startsWith(QStringLiteral("https://"))
        || lower.startsWith(QStringLiteral("file://")))
        return cleanIntakeUrl(text);
    // Landed batch878/718 helpers win over batch617's inline
    // versions: bareHostUrl uses http for loopback, searchUrl
    // builds the query to fit the URL cap.
    const QString host = bareHostUrl(text);
    if (!host.isEmpty()) return host;
    return searchUrl(text);
}
QString BrowserBackend::openInput(const QString& input) {
    const QString text = stripSpoof(input.trimmed());
    if (text.isEmpty()) {
        m_error = QStringLiteral("Type an address or a search first.");
        emit changed(); return QString();
    }
    const QString url = normalizeInput(text);
    if (url.isEmpty()) {
        m_error = QStringLiteral("That address could not be opened.");
        emit changed(); return QString();
    }
    // batch617 F10: record history only after the external open
    // actually starts -- a failed open was never visited.
    if (!openUrlTrustedHandler(QUrl(url))) {
        m_error = QStringLiteral(
            "No default browser could be opened for that address.");
        emit changed(); return QString();
    }
    // History label: the cleaned address, or the (spoof-stripped,
    // capped) search text -- never raw input with credentials.
    const bool isSearch =
        url.startsWith(QStringLiteral("https://duckduckgo.com/?q="));
    m_history.prepend(QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("input"), isSearch ? text.left(256) : url},
        {QStringLiteral("url"), url},
        {QStringLiteral("when"),
         QDateTime::currentDateTime().toString(Qt::ISODate)}});
    while (m_history.size() > kMaxHistory) m_history.removeLast();
    persist();  // success clears a stale error
    return url;
}
void BrowserBackend::addBookmark(const QString& title,
                                 const QString& url) {
    // batch617 F7: bookmark what Go would open (search text
    // bookmarks its DuckDuckGo page), never duplicate a URL --
    // re-bookmarking updates the existing title instead.
    // Never turn pasted script or data URLs into search bookmarks.
    const QString input = stripSpoof(url.trimmed());
    const QString scheme = QUrl(input).scheme().toLower();
    const QString cleaned = scheme == QStringLiteral("javascript")
            || scheme == QStringLiteral("data") || scheme == QStringLiteral("vbscript")
        ? QString() : normalizeInput(input);
    if (cleaned.isEmpty()) {
        m_error = QStringLiteral(
            "A bookmark needs an http, https or file address.");
        emit changed(); return;
    }
    QString human = title.trimmed();
    if (human.isEmpty() || human == url.trimmed()) {
        const QUrl u(cleaned);
        human = u.host().isEmpty() ? cleaned : u.host();
        if (cleaned.startsWith(
                QStringLiteral("https://duckduckgo.com/?q=")))
            human = stripSpoof(url.trimmed()).left(256);
    }
    for (auto& entry : m_bookmarks) {
        QVariantMap m = entry.toMap();
        if (m.value(QStringLiteral("url")).toString() == cleaned) {
            m[QStringLiteral("title")] = cleanTitle(human, cleaned);
            entry = m; persist(); return;
        }
    }
    if (m_bookmarks.size() >= kMaxBookmarks) {
        m_error = QStringLiteral("Bookmarks are full (10000). Remove one first.");
        emit changed(); return;
    }
    m_bookmarks << QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("title"), cleanTitle(human, cleaned)},
        {QStringLiteral("url"), cleaned}};
    persist();
}
void BrowserBackend::updateBookmark(const QString& id,
                                    const QString& title) {
    for (auto& entry : m_bookmarks) {
        QVariantMap m = entry.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("title")] = cleanTitle(
                title, m.value(QStringLiteral("url")).toString());
            entry = m; break;
        }
    }
    persist();
}
void BrowserBackend::removeBookmark(const QString& id) {
    for (int i = 0; i < m_bookmarks.size(); ++i)
        if (m_bookmarks[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_bookmarks.removeAt(i); break; }
    persist();
}
void BrowserBackend::removeHistory(const QString& id) {
    for (int i = 0; i < m_history.size(); ++i)
        if (m_history[i].toMap().value(QStringLiteral("id")).toString()
                == id) {
            m_history.removeAt(i); break;
        }
    persist();
}
void BrowserBackend::clearHistory() { m_history.clear(); persist(); }
// batch617 F6: File > New Window launches a fresh copy of this
// app (one window per process), scrubbed env like handler opens.
void BrowserBackend::newWindow() {
    QProcess proc;
    proc.setProgram(QCoreApplication::applicationFilePath());
    proc.setProcessEnvironment(scrubbedEnv());
    if (!proc.startDetached()) {
        m_error = QStringLiteral("A new window could not be opened.");
        emit changed();
    }
}
