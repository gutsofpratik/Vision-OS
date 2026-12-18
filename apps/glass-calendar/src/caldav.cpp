#include "caldav.h"
#include <QAuthenticator>
#include <QBuffer>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslError>
#include <QXmlStreamReader>

namespace {
const char* kDavNs = "DAV:";
const char* kCalNs = "urn:ietf:params:xml:ns:caldav";
const char* kAppleNs = "http://apple.com/ns/ical/";

QString localName(const QStringView& n) { return n.toString(); }

// ETags arrive quoted (sometimes weak: W/"…"). Normalise once so
// comparisons and If-Match use the same form; If-Match re-quotes.
QString normalizeEtag(QString etag) {
    etag = etag.trimmed();
    if (etag.startsWith(QStringLiteral("W/"))) etag = etag.mid(2).trimmed();
    if (etag.size() >= 2 && etag.startsWith(QLatin1Char('"'))
        && etag.endsWith(QLatin1Char('"')))
        etag = etag.mid(1, etag.size() - 2);
    return etag;
}

QByteArray propfindBody(const QByteArray& props) {
    return QByteArrayLiteral(
               "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
               "<D:propfind xmlns:D=\"DAV:\" "
               "xmlns:C=\"urn:ietf:params:xml:ns:caldav\" "
               "xmlns:A=\"http://apple.com/ns/ical/\">"
               "<D:prop>") + props
        + QByteArrayLiteral("</D:prop></D:propfind>");
}
} // namespace

CalDavClient::CalDavClient(QObject* parent) : QObject(parent) {
    connect(&m_net, &QNetworkAccessManager::authenticationRequired, this,
            [this](QNetworkReply* reply, QAuthenticator* auth) {
                // Answer the challenge once per request. A second
                // challenge means the credentials were refused:
                // leave it unanswered so Qt surfaces the 401.
                if (reply->property("glassAuthTried").toBool()) return;
                reply->setProperty("glassAuthTried", true);
                auth->setUser(m_user);
                auth->setPassword(m_password);
            });
}

void CalDavClient::request(const QByteArray& method, const QUrl& url,
                           const QByteArray& body,
                           const QByteArray& contentType, int depth,
                           const QMap<QByteArray, QByteArray>& headers,
                           Callback cb) {
    QNetworkRequest req(url);
    req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setRawHeader("User-Agent", "GlassCalendar/0.1 (GlassOS)");
    if (!contentType.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    if (depth >= 0) req.setRawHeader("Depth", QByteArray::number(depth));
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it)
        req.setRawHeader(it.key(), it.value());
    QBuffer* buffer = nullptr;
    QNetworkReply* reply = nullptr;
    if (method == "GET" || method == "DELETE") {
        reply = (method == "GET") ? m_net.get(req) : m_net.deleteResource(req);
    } else if (method == "PUT") {
        reply = m_net.put(req, body);
    } else if (method == "POST") {
        reply = m_net.post(req, body);
    } else {
        // PROPFIND / REPORT and friends. The buffer must outlive the
        // reply; parent it to the reply so it dies with it.
        buffer = new QBuffer();
        buffer->setData(body);
        buffer->open(QIODevice::ReadOnly);
        reply = m_net.sendCustomRequest(req, method, buffer);
        buffer->setParent(reply);
    }
    ++m_inFlight;
    connect(reply, &QNetworkReply::sslErrors, reply,
            [reply](const QList<QSslError>& errors) {
                // Never ignore: record the first problem and abort so
                // the finished handler reports it verbatim.
                if (!errors.isEmpty())
                    reply->setProperty("glassSslError",
                                       errors.first().errorString());
                reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this, [this, reply, cb, url]() {
        --m_inFlight;
        Response r;
        r.status = reply->attribute(
                        QNetworkRequest::HttpStatusCodeAttribute).toInt();
        r.body = reply->readAll();
        r.etag = normalizeEtag(QString::fromLatin1(
            reply->rawHeader("ETag")));
        const QString ssl = reply->property("glassSslError").toString();
        const QNetworkReply::NetworkError netErr = reply->error();
        if (!ssl.isEmpty()) {
            r.error = QStringLiteral("TLS certificate problem at %1: %2. "
                                     "The connection was refused.")
                          .arg(url.host(), ssl);
        } else if (r.status == 401 || r.status == 403) {
            r.error = QStringLiteral(
                "The server refused the username or password (HTTP %1). "
                "Check the account details — app passwords are required "
                "by some providers.").arg(r.status);
        } else if (r.status >= 400) {
            r.error = QStringLiteral("The server answered HTTP %1 for %2.")
                          .arg(r.status).arg(url.toString());
        } else if (netErr != QNetworkReply::NoError && r.status == 0) {
            r.offline = netErr == QNetworkReply::HostNotFoundError
                || netErr == QNetworkReply::ConnectionRefusedError
                || netErr == QNetworkReply::TimeoutError
                || netErr == QNetworkReply::NetworkSessionFailedError
                || netErr == QNetworkReply::TemporaryNetworkFailureError
                || netErr == QNetworkReply::ProxyConnectionRefusedError
                || netErr == QNetworkReply::ProxyNotFoundError
                || netErr == QNetworkReply::ProxyTimeoutError;
            r.error = r.offline
                ? QStringLiteral("Could not reach %1 (%2). You appear to "
                                 "be offline or the server is down; "
                                 "nothing was changed.")
                      .arg(url.host(), reply->errorString())
                : QStringLiteral("Network error talking to %1: %2.")
                      .arg(url.host(), reply->errorString());
        }
        reply->deleteLater();
        if (cb) cb(r);
    });
}

QList<CalDavClient::DavResource> CalDavClient::parseMultistatus(
    const QByteArray& body, const QUrl& base) {
    QList<DavResource> out;
    QXmlStreamReader xml(body);
    DavResource* cur = nullptr;
    QStringList path; // element local-names inside <response>
    QString text;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString name = localName(xml.name());
            const QString ns = xml.namespaceUri().toString();
            if (name == QStringLiteral("response") && ns == QLatin1String(kDavNs)) {
                out.append(DavResource());
                cur = &out.last();
                path.clear();
            } else if (cur) {
                path << name;
                text.clear();
                if (name == QStringLiteral("calendar")
                    && ns == QLatin1String(kCalNs))
                    cur->isCalendar = true;
                if (name == QStringLiteral("principal")
                    && ns == QLatin1String(kDavNs))
                    cur->isPrincipal = true;
                if (name == QStringLiteral("comp")
                    && ns == QLatin1String(kCalNs)) {
                    const QString comp = xml.attributes()
                                             .value(QStringLiteral("name"))
                                             .toString().toUpper();
                    if (!comp.isEmpty() && !cur->components.contains(comp))
                        cur->components << comp;
                }
            }
        } else if (token == QXmlStreamReader::Characters) {
            text += xml.text().toString();
        } else if (token == QXmlStreamReader::EndElement) {
            const QString name = localName(xml.name());
            if (name == QStringLiteral("response")) {
                cur = nullptr;
                path.clear();
                continue;
            }
            if (!cur) continue;
            const QString value = text.trimmed();
            const QString parent = path.size() >= 2 ? path[path.size() - 2]
                                                    : QString();
            if (name == QStringLiteral("href")) {
                const QString resolved = base.resolved(QUrl(value)).toString();
                if (parent == QStringLiteral("current-user-principal"))
                    cur->principalHref = resolved;
                else if (parent == QStringLiteral("calendar-home-set"))
                    cur->calendarHomeHref = resolved;
                else if (cur->href.isEmpty())
                    cur->href = resolved;
            } else if (name == QStringLiteral("getetag")) {
                cur->etag = normalizeEtag(value);
            } else if (name == QStringLiteral("displayname")) {
                cur->displayName = value;
            } else if (name == QStringLiteral("calendar-color")) {
                // #rrggbbaa (Apple) or #rrggbb; keep the rgb part.
                if (value.startsWith(QLatin1Char('#')) && value.size() >= 7)
                    cur->calendarColor = value.left(7).toLower();
            } else if (name == QStringLiteral("calendar-data")) {
                cur->calendarData = text; // keep whitespace: iCalendar
            } else if (name == QStringLiteral("status")
                       && parent == QStringLiteral("propstat")) {
                // "HTTP/1.1 200 OK"
                const QStringList bits = value.split(QLatin1Char(' '));
                if (bits.size() >= 2) cur->status = bits[1].toInt();
            }
            if (!path.isEmpty() && path.last() == name) path.removeLast();
            text.clear();
        }
    }
    return out;
}

void CalDavClient::propfind(
    const QUrl& url, int depth, const QByteArray& propsXml,
    std::function<void(const Response&, const QList<DavResource>&)> cb) {
    request("PROPFIND", url, propfindBody(propsXml),
            "application/xml; charset=utf-8", depth, {},
            [url, cb](const Response& r) {
                QList<DavResource> resources;
                if (r.status == 207)
                    resources = parseMultistatus(r.body, url);
                cb(r, resources);
            });
}

namespace {
QByteArray kDiscoveryProps() {
    return QByteArrayLiteral(
        "<D:current-user-principal/><C:calendar-home-set/>"
        "<D:displayname/><D:resourcetype/>"
        "<A:calendar-color/><C:supported-calendar-component-set/>");
}
bool holdsEvents(const CalDavClient::DavResource& r) {
    return r.isCalendar
        && (r.components.isEmpty()
            || r.components.contains(QStringLiteral("VEVENT"))
            || r.components.contains(QStringLiteral("VTODO")));
}
} // namespace

void CalDavClient::discover(const QUrl& serverUrl, DiscoveryCallback cb) {
    // Candidate starting points, most specific first. A bare root
    // usually redirects /.well-known/caldav to the real DAV endpoint.
    QList<QUrl> starts;
    const QString path = serverUrl.path();
    if (path.isEmpty() || path == QStringLiteral("/")) {
        QUrl wk = serverUrl;
        wk.setPath(QStringLiteral("/.well-known/caldav"));
        starts << wk << serverUrl;
    } else {
        starts << serverUrl;
    }
    auto state = std::make_shared<Discovery>();
    auto tryStart = std::make_shared<std::function<void(int)>>();
    auto listHome = std::make_shared<std::function<void(const QUrl&)>>();
    auto finish = [cb, state]() { cb(*state); };

    *listHome = [this, state, finish, tryStart, starts](const QUrl& home) {
        propfind(home, 1, kDiscoveryProps(),
                 [state, finish, tryStart, starts, home](
                     const Response& r, const QList<DavResource>& resources) {
            QList<CalDavClient::DavResource> calendars;
            for (const auto& res : resources)
                if (holdsEvents(res)) calendars << res;
            if (!calendars.isEmpty()) {
                state->ok = true;
                state->calendarHomeHref = home.toString();
                state->calendars = calendars;
                finish();
                return;
            }
            // The URL itself may be one collection (Depth:1 on a
            // collection lists its objects, not itself as calendar).
            state->error = r.error.isEmpty()
                ? QStringLiteral("No calendars were found at %1. Check "
                                 "the server address — it should point "
                                 "at the CalDAV service, not a web page.")
                      .arg(home.toString())
                : r.error;
            state->offline = r.offline;
            (*tryStart)(int(starts.size())); // exhausted: report
        });
    };

    *tryStart = [this, state, finish, listHome, starts, tryStart](int i) {
        if (i >= starts.size()) { finish(); return; }
        const QUrl start = starts[i];
        propfind(start, 0, kDiscoveryProps(),
                 [this, state, finish, listHome, tryStart, i, start](
                     const Response& r,
                     const QList<DavResource>& resources) {
            if (r.status != 207 || resources.isEmpty()) {
                if (!r.error.isEmpty()) {
                    state->error = r.error;
                    state->offline = r.offline;
                    // Wrong credentials / offline will not heal by
                    // trying the next candidate URL.
                    if (r.offline || r.status == 401 || r.status == 403) {
                        finish();
                        return;
                    }
                }
                (*tryStart)(i + 1);
                return;
            }
            const DavResource& self = resources.first();
            if (holdsEvents(self)) {
                // The given URL is a single calendar collection.
                state->ok = true;
                state->calendarHomeHref = start.toString();
                state->calendars = {self};
                if (state->calendars.first().href.isEmpty())
                    state->calendars.first().href = start.toString();
                finish();
                return;
            }
            if (!self.calendarHomeHref.isEmpty()) {
                (*listHome)(QUrl(self.calendarHomeHref));
                return;
            }
            if (!self.principalHref.isEmpty()
                && self.principalHref != start.toString()) {
                state->principalHref = self.principalHref;
                propfind(QUrl(self.principalHref), 0, kDiscoveryProps(),
                         [state, finish, listHome, tryStart, i](
                             const Response& r2,
                             const QList<DavResource>& principals) {
                    if (r2.status == 207 && !principals.isEmpty()
                        && !principals.first().calendarHomeHref.isEmpty()) {
                        (*listHome)(QUrl(principals.first().calendarHomeHref));
                        return;
                    }
                    state->error = r2.error.isEmpty()
                        ? QStringLiteral("The server named a principal "
                                         "but no calendar home set; "
                                         "discovery cannot continue.")
                        : r2.error;
                    state->offline = r2.offline;
                    (*tryStart)(i + 1);
                });
                return;
            }
            // No principal advertised: maybe this URL is the home.
            (*listHome)(start);
        });
    };
    (*tryStart)(0);
}

void CalDavClient::calendarQuery(const QUrl& collection, bool todos,
                                 const QDateTime& fromUtc,
                                 const QDateTime& toUtc, Callback cb) {
    QByteArray filter;
    if (todos) {
        filter = QByteArrayLiteral(
            "<C:comp-filter name=\"VCALENDAR\">"
            "<C:comp-filter name=\"VTODO\"/></C:comp-filter>");
    } else {
        filter = QByteArrayLiteral(
                 "<C:comp-filter name=\"VCALENDAR\">"
                 "<C:comp-filter name=\"VEVENT\">"
                 "<C:time-range start=\"")
            + fromUtc.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"))
                  .toLatin1()
            + QByteArrayLiteral("\" end=\"")
            + toUtc.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"))
                  .toLatin1()
            + QByteArrayLiteral("\"/></C:comp-filter></C:comp-filter>");
    }
    const QByteArray body =
        QByteArrayLiteral(
            "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
            "<C:calendar-query xmlns:D=\"DAV:\" "
            "xmlns:C=\"urn:ietf:params:xml:ns:caldav\">"
            "<D:prop><D:getetag/><C:calendar-data/></D:prop>"
            "<C:filter>") + filter
        + QByteArrayLiteral("</C:filter></C:calendar-query>");
    request("REPORT", collection, body, "application/xml; charset=utf-8",
            1, {}, std::move(cb));
}

void CalDavClient::listEtags(const QUrl& collection, Callback cb) {
    request("PROPFIND", collection,
            propfindBody(QByteArrayLiteral("<D:getetag/>"
                                           "<D:resourcetype/>")),
            "application/xml; charset=utf-8", 1, {}, std::move(cb));
}
