#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <functional>

// CalDAV (RFC 4791) transport: authenticated PROPFIND / REPORT / PUT /
// DELETE over QNetworkAccessManager, WebDAV multistatus parsing, and
// principal -> calendar-home -> collections discovery. No calendar
// semantics live here; CalendarBackend owns reconciliation.
//
// Auth: HTTP Basic/Digest via the authenticationRequired challenge
// (credentials are snapshotted per request and supplied once; a
// second challenge is a hard 401, never a retry loop). TLS errors
// abort the request — they are reported, never ignored. Transient
// failures (429/502/503/504, offline-class network errors) retry
// with backoff + jitter, honouring Retry-After, but only when the
// request is safe to repeat: read-only verbs, or PUT/DELETE carrying
// (response bodies are capped at 64 MiB, security batch114).
// an If-Match / If-None-Match precondition. 401/403/412 never retry.
class CalDavClient : public QObject {
    Q_OBJECT
public:
    explicit CalDavClient(QObject* parent = nullptr);

    void setCredentials(const QString& user, const QString& password) {
        m_user = user; m_password = password;
    }
    void clearCredentials() { m_user.clear(); m_password.clear(); }
    bool busy() const { return m_inFlight > 0; }

    struct Response {
        int status = 0;        // HTTP status, 0 = never reached server
        QByteArray body;
        QString etag;          // ETag response header, unquoted-normalised
        QString error;         // human, honest; empty only on 2xx
        bool offline = false;  // DNS/connect/timeout class of failure
        bool authFailed = false; // 401/403: stop, do not hammer on
        int attempts = 1;      // >1 when backoff retries happened
        QString finalUrl;      // after redirects, when it moved
    };
    using Callback = std::function<void(const Response&)>;

    // One request. `depth` < 0 omits the Depth header. Custom verbs
    // (PROPFIND/REPORT) go through sendCustomRequest.
    void request(const QByteArray& method, const QUrl& url,
                 const QByteArray& body, const QByteArray& contentType,
                 int depth, const QMap<QByteArray, QByteArray>& headers,
                 Callback cb);

    struct DavResource {
        QString href;          // absolute URL string
        QString etag;
        QString displayName;
        QString calendarColor; // #rrggbb or ""
        bool isCalendar = false;
        bool isPrincipal = false;
        QStringList components;      // VEVENT/VTODO the collection holds
        QString principalHref;       // current-user-principal
        QString calendarHomeHref;    // calendar-home-set
        QString calendarData;        // REPORT calendar-data payload
        int status = 0;              // per-resource propstat status
    };
    // Parses a 207 multistatus body; hrefs resolved against `base`
    // and kept only when same-origin with it (security batch436:
    // server-named foreign hrefs must never become authenticated
    // request targets), userinfo/fragment stripped.
    // When `ok` is given it reports whether the body really was a
    // well-formed DAV multistatus — callers must not treat an
    // unparseable 207 (proxy error page, truncated body) as an
    // empty collection, or deletion detection would wipe locals.
    static QList<DavResource> parseMultistatus(const QByteArray& body,
                                               const QUrl& base,
                                               bool* ok = nullptr);

    struct Discovery {
        bool ok = false;
        QString error;
        bool offline = false;
        bool authFailed = false;
        QString principalHref;
        QString calendarHomeHref;
        QList<DavResource> calendars; // collections holding VEVENT/VTODO
    };
    using DiscoveryCallback = std::function<void(const Discovery&)>;
    // serverUrl may be a host root, a principal URL, a calendar-home
    // URL or a single collection URL; each shape is tried in order
    // (/.well-known/caldav first for bare roots). Fails honestly with
    // the last server error when nothing calendar-shaped answers.
    void discover(const QUrl& serverUrl, DiscoveryCallback cb);

    // REPORT calendar-query (time-range for VEVENT, unbounded VTODO)
    // asking for getetag + calendar-data.
    void calendarQuery(const QUrl& collection, bool todos,
                       const QDateTime& fromUtc, const QDateTime& toUtc,
                       Callback cb);
    // PROPFIND Depth:1 getetag listing (deletion detection).
    void listEtags(const QUrl& collection, Callback cb);
    // PROPFIND Depth:0 getetag for one resource (conflict repair:
    // learn the server's current etag after a 412). Response.etag
    // carries it; status 404 means the resource is gone.
    void fetchEtag(const QUrl& url, Callback cb);

private:
    void requestAttempt(const QByteArray& method, const QUrl& url,
                        const QByteArray& body,
                        const QByteArray& contentType, int depth,
                        const QMap<QByteArray, QByteArray>& headers,
                        int attempt, int redirects, bool stripAuth,
                        Callback cb);
    void propfind(const QUrl& url, int depth, const QByteArray& propsXml,
                  std::function<void(const Response&,
                                     const QList<DavResource>&)> cb);
    QNetworkAccessManager m_net;
    QString m_user, m_password;
    int m_inFlight = 0;
};
