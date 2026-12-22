#include "backend.h"
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <QXmlStreamReader>

namespace {
// Security batch113: feed bodies are server-controlled. Cap the
// download (16 MiB is far beyond a real RSS/Atom feed listing
// 100 episodes) and bound the transfer, so a hostile or broken
// feed cannot stream unbounded data into readAll() memory or
// leave the fetch busy forever. Weather/CalDAV already set a
// transfer timeout; Podcasts set neither.
constexpr qint64 kMaxFeedBytes = 16 * 1024 * 1024;
QString stripHtml(const QString& in) {
    QString s = in;
    s.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    s = s.simplified();
    if (s.size() > 280) s = s.left(280) + QStringLiteral("…");
    return s;
}
// Handler opens (security batch66): QDesktopServices openUrl
// handed the episode link to the user's chosen handler with the full
// inherited env, so LD_PRELOAD/BASH_ENV and a shadow-first PATH
// rode into that handler (often first-party glass-files/
// glass-browser). Trusted xdg-open (xdg-utils is a declared
// dependency) resolves the same mimeapps handler and spawns it
// scrubbed (batch58/65 route); absent/unstartable is the honest
// false, never an env-inheriting fallback. Temp fake only under
// explicit GLASS_PODCASTS_TEST_HARNESS=1; a home shadow never is.
bool openUrlTrustedHandler(const QUrl& url) {
    QString exe;
    if (qEnvironmentVariable("GLASS_PODCASTS_TEST_HARNESS")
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

PodcastsBackend::PodcastsBackend(QObject* parent) : QObject(parent) { load(); }

QString PodcastsBackend::storePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/subscriptions.json");
}

void PodcastsBackend::load() {
    QFile f(storePath());
    if (!f.open(QIODevice::ReadOnly)) return; // first run: no subscriptions
    QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
    for (const QJsonValue& v : arr) {
        QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("url")).toString().isEmpty()) continue;
        m_subs << QVariantMap{
            {QStringLiteral("url"), o.value(QStringLiteral("url")).toString()},
            {QStringLiteral("title"), o.value(QStringLiteral("title")).toString()}};
    }
}

void PodcastsBackend::save() const {
    QJsonArray arr;
    for (const QVariant& v : m_subs) {
        QVariantMap s = v.toMap();
        arr << QJsonObject{
            {QStringLiteral("url"), s.value(QStringLiteral("url")).toString()},
            {QStringLiteral("title"), s.value(QStringLiteral("title")).toString()}};
    }
    QFile f(storePath());
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
}

void PodcastsBackend::subscribe(const QString& url) { fetch(url.trimmed(), true); }
void PodcastsBackend::openFeed(const QString& url) { fetch(url.trimmed(), false); }

void PodcastsBackend::unsubscribe(const QString& url) {
    for (int i = 0; i < m_subs.size(); ++i) {
        if (m_subs.at(i).toMap().value(QStringLiteral("url")).toString() == url) {
            m_subs.removeAt(i);
            break;
        }
    }
    if (m_currentUrl == url) {
        m_currentUrl.clear();
        m_feedTitle.clear();
        m_episodes.clear();
    }
    save();
    emit changed();
}

void PodcastsBackend::openLink(const QString& url) {
    QUrl u(url);
    if (u.scheme() == QStringLiteral("http") || u.scheme() == QStringLiteral("https")) {
        if (!openUrlTrustedHandler(u)) {
            m_error = QStringLiteral("No browser could be opened for that link.");
            emit changed();
        }
    }
}

void PodcastsBackend::fetch(const QString& url, bool addIfNew) {
    QUrl u(url);
    if (!u.isValid() || (u.scheme() != QStringLiteral("http")
                         && u.scheme() != QStringLiteral("https"))) {
        m_error = QStringLiteral("Enter a full podcast RSS feed URL starting "
                                 "with https:// — that does not look like one.");
        emit changed();
        return;
    }
    m_error.clear();
    ++m_pending;
    emit changed();
    QNetworkRequest req(u);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("GlassOS Podcasts/0.1"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);
    QNetworkReply* reply = m_net.get(req);
    connect(reply, &QNetworkReply::downloadProgress, reply,
            [reply](qint64 received, qint64) {
                if (received > kMaxFeedBytes) {
                    reply->setProperty("glassFeedTooLarge", true);
                    reply->abort();
                }
            });
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, addIfNew] {
        const bool tooLarge =
            reply->property("glassFeedTooLarge").toBool();
        const QByteArray body = tooLarge ? QByteArray()
                                         : reply->readAll();
        const QNetworkReply::NetworkError netError = reply->error();
        const QString netErrorText = reply->errorString();
        reply->deleteLater();
        --m_pending;
        if (tooLarge || body.size() > kMaxFeedBytes) {
            m_error = QStringLiteral(
                "That feed is too large to read safely (over "
                "16 MiB), so nothing was added. Check the URL "
                "is a podcast RSS feed, not an audio file.");
            emit changed();
            return;
        }
        if (netError != QNetworkReply::NoError) {
            m_error = QStringLiteral("Could not fetch that feed (")
                + netErrorText
                + QStringLiteral("). Check the URL and your connection — "
                                 "nothing was added.");
            emit changed();
            return;
        }
        // Parse RSS 2.0 (channel/item) and, minimally, Atom (feed/entry).
        QXmlStreamReader xml(body);
        QString feedTitle;
        QVariantList episodes;
        bool inItem = false;
        QVariantMap ep;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                QString name = xml.name().toString();
                if (name == QStringLiteral("item") || name == QStringLiteral("entry")) {
                    inItem = true;
                    ep.clear();
                } else if (name == QStringLiteral("enclosure") && inItem) {
                    ep[QStringLiteral("audio")] =
                        xml.attributes().value(QStringLiteral("url")).toString();
                } else if (name == QStringLiteral("link") && inItem) {
                    QString href = xml.attributes().value(QStringLiteral("href")).toString();
                    QString text = xml.readElementText().trimmed();
                    ep[QStringLiteral("link")] = href.isEmpty() ? text : href;
                } else if (name == QStringLiteral("title")) {
                    QString text = xml.readElementText().trimmed();
                    if (inItem) ep[QStringLiteral("title")] = text;
                    else if (feedTitle.isEmpty()) feedTitle = text;
                } else if ((name == QStringLiteral("pubDate")
                            || name == QStringLiteral("published")
                            || name == QStringLiteral("updated")) && inItem) {
                    if (!ep.contains(QStringLiteral("date")))
                        ep[QStringLiteral("date")] = xml.readElementText().trimmed();
                } else if ((name == QStringLiteral("description")
                            || name == QStringLiteral("summary")) && inItem) {
                    if (!ep.contains(QStringLiteral("summary")))
                        ep[QStringLiteral("summary")] =
                            stripHtml(xml.readElementText());
                }
            } else if (xml.isEndElement()) {
                QString name = xml.name().toString();
                if ((name == QStringLiteral("item") || name == QStringLiteral("entry"))
                    && inItem) {
                    inItem = false;
                    if (!ep.value(QStringLiteral("title")).toString().isEmpty())
                        episodes << ep;
                    if (episodes.size() >= 100) break;
                }
            }
        }
        if (xml.hasError() && episodes.isEmpty()) {
            m_error = QStringLiteral("That URL did not return a readable RSS "
                                     "feed (") + xml.errorString()
                + QStringLiteral("). Nothing was added.");
            emit changed();
            return;
        }
        if (episodes.isEmpty()) {
            m_error = QStringLiteral("That feed parsed but contains no episodes "
                                     "with titles, so there is nothing to list.");
            emit changed();
            return;
        }
        m_feedTitle = feedTitle.isEmpty() ? url : feedTitle;
        m_currentUrl = url;
        m_episodes = episodes;
        m_error.clear();
        if (addIfNew) {
            bool known = false;
            for (int i = 0; i < m_subs.size(); ++i) {
                QVariantMap s = m_subs.at(i).toMap();
                if (s.value(QStringLiteral("url")).toString() == url) {
                    s[QStringLiteral("title")] = m_feedTitle;
                    m_subs[i] = s;
                    known = true;
                    break;
                }
            }
            if (!known)
                m_subs << QVariantMap{{QStringLiteral("url"), url},
                                      {QStringLiteral("title"), m_feedTitle}};
            save();
        }
        emit changed();
    });
}
