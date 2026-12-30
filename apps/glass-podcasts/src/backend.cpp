#include "backend.h"
#include "feedparse.h"
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
// Security batch113: feed bodies are server-controlled. Cap the
// download (16 MiB is far beyond a real RSS/Atom feed listing
// 100 episodes) and bound the transfer, so a hostile or broken
// feed cannot stream unbounded data into readAll() memory or
// leave the fetch busy forever. Weather/CalDAV already set a
// transfer timeout; Podcasts set neither.
constexpr qint64 kMaxFeedBytes = 16 * 1024 * 1024;
// Security batch381: the stored subscriptions list is just
// url+title pairs (1 MiB holds thousands). load() readAll()ed
// whatever sat at subscriptions.json in the constructor, so a
// planted FIFO (or symlink to one / to /dev/zero) hung Podcasts
// on open forever and a huge store streamed whole into memory.
// Judge the opened fd itself (symlink-swap-proof): regular file
// only, bounded read; anything else reads as no subscriptions.
constexpr qint64 kMaxStoreBytes = 1024 * 1024;
bool readBoundedStore(const QString& path, QByteArray* out) {
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode)
              && st.st_size <= kMaxStoreBytes;
    QByteArray data;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxStoreBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (ok) *out = data;
    return ok;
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
// Security batch1200: subscriptions.json holds every
// subscribed feed URL -- private/paid feeds carry access
// tokens in the URL -- plus titles. Batch381 bounded the
// load, but save() still opened a bare QFile WriteOnly: the
// store landed default-umask 0644 (other local accounts can
// read tokenized feed URLs wherever home is traversable), a
// loose pre-existing store stayed loose, a planted symlink at
// the store path was truncated and written through (target
// outside AppData clobbered), and a planted FIFO blocked the
// save on open forever. Drop a planted symlink first so the
// save lands as a regular file here (the atomic rename also
// replaces a FIFO entry instead of blocking on it), checked
// write + flush so a short write never commits a truncated
// temp, and 0600 on the open temp so the renamed store is
// owner-only from birth.
bool writePrivateSubscriptions(const QString& path,
                               const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (f.write(bytes) != bytes.size() || !f.flush()) {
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
} // namespace

PodcastsBackend::PodcastsBackend(QObject* parent) : QObject(parent) { load(); }

QString PodcastsBackend::storePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/subscriptions.json");
}

void PodcastsBackend::load() {
    QByteArray raw;
    // First run (missing), non-regular or oversize store: no
    // subscriptions, and the app still opens (batch381).
    if (!readBoundedStore(storePath(), &raw)) return;
    // Frontend batch607: a damaged store is not a first run --
    // say so instead of silently showing no subscriptions.
    QJsonParseError parseError;
    QJsonArray arr = QJsonDocument::fromJson(raw, &parseError).array();
    if (parseError.error != QJsonParseError::NoError) {
        m_error = QStringLiteral("Your saved subscriptions could not be "
                                 "read (the store file is damaged), so "
                                 "none were loaded.");
        return;
    }
    for (const QJsonValue& v : arr) {
        QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("url")).toString().isEmpty()) continue;
        bool dup = false;
        for (const QVariant& existing : m_subs)
            if (existing.toMap().value(QStringLiteral("url")).toString()
                == o.value(QStringLiteral("url")).toString()) dup = true;
        if (dup) continue;
        // batch821: a pre-fix store can hold a spoofing/oversize
        // feed title; clean on load so it never reaches the
        // sidebar or the next save.
        m_subs << QVariantMap{
            {QStringLiteral("url"), o.value(QStringLiteral("url")).toString()},
            {QStringLiteral("title"),
             FeedParse::cleanText(
                 o.value(QStringLiteral("title")).toString(), 512)}};
    }
}

bool PodcastsBackend::save() {
    QJsonArray arr;
    for (const QVariant& v : m_subs) {
        QVariantMap s = v.toMap();
        arr << QJsonObject{
            {QStringLiteral("url"), s.value(QStringLiteral("url")).toString()},
            {QStringLiteral("title"), s.value(QStringLiteral("title")).toString()}};
    }
    const QByteArray bytes =
        QJsonDocument(arr).toJson(QJsonDocument::Indented);
    return writePrivateSubscriptions(storePath(), bytes);
}

void PodcastsBackend::subscribe(const QString& url) { fetch(url.trimmed(), true); }
void PodcastsBackend::openFeed(const QString& url) { fetch(url.trimmed(), false); }

void PodcastsBackend::unsubscribe(const QString& url) {
    ++m_generation; // F7: an in-flight fetch must not undo this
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
    if (!save())
        m_error = QStringLiteral("That change could not be saved to "
                                 "disk, so it may not survive relaunch.");
    emit changed();
}

void PodcastsBackend::openLink(const QString& url) {
    // batch821 defense in depth (feedparse already cleans): never
    // hand the handler a credentialed/host-disguised or feed-sized
    // URL, whatever the caller passes.
    QUrl u(url.trimmed());
    const bool openable = url.trimmed().size() <= 8192
        && u.isValid() && !u.host().isEmpty()
        && (u.scheme() == QStringLiteral("http")
            || u.scheme() == QStringLiteral("https"));
    if (!openable) {
        m_error = QStringLiteral("That episode link could not be opened.");
        emit changed();
        return;
    }
    u.setUserInfo(QString());
    if (!openUrlTrustedHandler(u)) {
        m_error = QStringLiteral("No browser could be opened for that link.");
        emit changed();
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
    m_warning = u.scheme() == QStringLiteral("http")
        ? QStringLiteral("This feed uses plain http, so it is fetched "
                         "without encryption. Prefer the https:// "
                         "address if the publisher offers one.")
        : QString();
    const quint64 generation = ++m_generation;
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
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, addIfNew, generation] {
        const bool tooLarge =
            reply->property("glassFeedTooLarge").toBool();
        const QByteArray body = tooLarge ? QByteArray()
                                         : reply->readAll();
        const QUrl replyUrl = reply->url();
        const QNetworkReply::NetworkError netError = reply->error();
        const QString netErrorText = reply->errorString();
        reply->deleteLater();
        --m_pending;
        if (generation != m_generation) { emit changed(); return; }
        if (tooLarge || body.size() > kMaxFeedBytes) {
            m_error = QStringLiteral(
                "That feed is too large to read safely (over "
                "16 MiB). Check the URL is a podcast RSS feed, "
                "not an audio file.")
                + (addIfNew ? QStringLiteral(" Nothing was added.")
                            : QStringLiteral(" Your subscription and "
                                             "episodes were kept."));
            emit changed();
            return;
        }
        if (netError != QNetworkReply::NoError) {
            m_error = QStringLiteral("Could not fetch that feed (")
                + netErrorText
                + QStringLiteral("). Check the URL and your connection.")
                + (addIfNew ? QStringLiteral(" Nothing was added.")
                            : QStringLiteral(" Your subscription and "
                                             "episodes were kept."));
            emit changed();
            return;
        }
        // Parse RSS 2.0 (channel/item) and, minimally, Atom
        // (feed/entry) in feedparse.h (backend538: Atom link rel,
        // relative-URL resolution, channel/feed title, published
        // over updated). Relative links resolve against the final
        // reply URL so redirects keep working.
        const FeedParse::Result parsed = FeedParse::parse(
            body, replyUrl.isValid() ? replyUrl : QUrl(url));
        const QString feedTitle = parsed.feedTitle;
        const QVariantList episodes = parsed.episodes;
        if (parsed.hasError && episodes.isEmpty()) {
            m_error = QStringLiteral("That URL did not return a readable RSS "
                                     "feed (") + parsed.errorString
                + QStringLiteral(").")
                + (addIfNew ? QStringLiteral(" Nothing was added.")
                            : QStringLiteral(" Your subscription and "
                                             "episodes were kept."));
            emit changed();
            return;
        }
        if (episodes.isEmpty()) {
            m_error = QStringLiteral("That feed parsed but contains no episodes "
                                     "with titles, so there is nothing to list.");
            emit changed();
            return;
        }
        // batch607: flag the 100-episode cap. FeedParse stops at
        // 100 and exposes no titled count, so a feed with exactly
        // 100 titled episodes also reads as truncated.
        m_truncated = episodes.size() >= 100;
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
            if (!save())
                m_error = QStringLiteral("Subscribed, but that could not "
                                         "be saved to disk, so it may "
                                         "not survive relaunch.");
        }
        emit changed();
    });
}
