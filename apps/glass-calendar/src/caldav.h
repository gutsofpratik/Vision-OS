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
// (credentials are supplied once per request; a second challenge is a
// hard 401, never a retry loop). TLS errors abort the request — they
// are reported, never ignored.
class CalDavClient : public QObject {
    Q_OBJECT
public:
    explicit CalDavClient(QObject* parent = nullptr);

    void setCredentials(const QString& user, const QString& password) {
        m_user = user; m_password = password;
    }
    bool busy() const { return m_inFlight > 0; }

    struct Response {
        int status = 0;        // HTTP status, 0 = never reached server
        QByteArray body;
        QString etag;          // ETag response header, unquoted-normalised
        QString error;         // human, honest; empty on 2xx/207
        bool offline = false;  // DNS/connect/timeout class of failure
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
    // Parses a 207 multistatus body; hrefs resolved against `base`.
    static QList<DavResource> parseMultistatus(const QByteArray& body,
                                               const QUrl& base);

    struct Discovery {
        bool ok = false;
        QString error;
        bool offline = false;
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

private:
    void propfind(const QUrl& url, int depth, const QByteArray& propsXml,
                  std::function<void(const Response&,
                                     const QList<DavResource>&)> cb);
    QNetworkAccessManager m_net;
    QString m_user, m_password;
    int m_inFlight = 0;
};
