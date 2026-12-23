#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QUrl>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(f.readAll(), &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// Handler opens (security batch66): QDesktopServices openUrl
// handed the address to the user's chosen handler with the full
// inherited env, so LD_PRELOAD/BASH_ENV and a shadow-first PATH
// rode into that handler (often first-party glass-files/
// glass-browser). Trusted xdg-open (xdg-utils is a declared
// dependency) resolves the same mimeapps handler and spawns it
// scrubbed (batch58/65 route); absent/unstartable is the honest
// false, never an env-inheriting fallback. Temp fake only under
// explicit GLASS_BROWSER_TEST_HARNESS=1; a home shadow never is.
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
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(env);
    return proc.startDetached();
}
} // namespace

BrowserBackend::BrowserBackend(QObject* parent) : QObject(parent) {
    m_bookmarks = loadList(QStringLiteral("bookmarks.json"));
    m_history = loadList(QStringLiteral("history.json"));
    // Share-sheet / x-scheme-handler intake: a URL argument is
    // shown in the address field and recorded in history. It is
    // NOT re-opened externally (that would loop back here when
    // this app is the default handler).
    for (const QString& arg : QCoreApplication::arguments().mid(1)) {
        if (arg.startsWith(QStringLiteral("http://"))
            || arg.startsWith(QStringLiteral("https://"))
            || arg.startsWith(QStringLiteral("file://"))) {
            m_initialUrl = arg;
            m_history.prepend(QVariantMap{
                {QStringLiteral("id"), newId()},
                {QStringLiteral("input"), arg},
                {QStringLiteral("url"), arg},
                {QStringLiteral("when"),
                 QDateTime::currentDateTime().toString(Qt::ISODate)}});
            persist();
            break;
        }
    }
}
void BrowserBackend::persist() {
    bool ok = saveList(QStringLiteral("bookmarks.json"), m_bookmarks)
           && saveList(QStringLiteral("history.json"), m_history);
    m_error = ok ? QString() : QStringLiteral("Could not write browser data in the app data folder.");
    emit changed();
}
QString BrowserBackend::openInput(const QString& input) {
    QString text = input.trimmed();
    if (text.isEmpty()) {
        m_error = QStringLiteral("Type an address or a search first."); emit changed();
        return QString();
    }
    QString url;
    bool looksLikeHost = !text.contains(QLatin1Char(' '))
        && (text.contains(QLatin1Char('.')) || text.startsWith(QStringLiteral("localhost")));
    if (text.startsWith(QStringLiteral("http://"))
        || text.startsWith(QStringLiteral("https://"))) url = text;
    else if (looksLikeHost) url = QStringLiteral("https://") + text;
    else url = QStringLiteral("https://duckduckgo.com/?q=")
             + QString::fromUtf8(QUrl::toPercentEncoding(text));
    m_history.prepend(QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("input"), text}, {QStringLiteral("url"), url},
        {QStringLiteral("when"),
         QDateTime::currentDateTime().toString(Qt::ISODate)}});
    while (m_history.size() > 200) m_history.removeLast();
    persist();
    if (!openUrlTrustedHandler(QUrl(url))) {
        m_error = QStringLiteral("No default browser could be opened for that address.");
        emit changed(); return QString();
    }
    return url;
}
void BrowserBackend::addBookmark(const QString& title, const QString& url) {
    if (url.trimmed().isEmpty()) {
        m_error = QStringLiteral("A bookmark needs an address."); emit changed(); return;
    }
    m_bookmarks << QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("title"),
         title.trimmed().isEmpty() ? url.trimmed() : title.trimmed()},
        {QStringLiteral("url"), url.trimmed()}};
    persist();
}
void BrowserBackend::removeBookmark(const QString& id) {
    for (int i = 0; i < m_bookmarks.size(); ++i)
        if (m_bookmarks[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_bookmarks.removeAt(i); break; }
    persist();
}
void BrowserBackend::clearHistory() { m_history.clear(); persist(); }
