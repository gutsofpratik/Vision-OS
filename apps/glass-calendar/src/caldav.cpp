#include "caldav.h"
#include <QAuthenticator>
#include <QBuffer>
#include <QDateTime>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QSslError>
#include <QTimer>
#include <QXmlStreamReader>

namespace {
const char* kDavNs = "DAV:";
const char* kCalNs = "urn:ietf:params:xml:ns:caldav";
// Response body cap (security batch114): the server is
// user-configured and sync runs unattended, so a hostile or
// broken server must not stream an unbounded body into memory
// (the 30 s transfer timeout alone still admits gigabytes on a
// fast link). 64 MiB is far above any real multistatus /
// calendar-data REPORT; past it the reply aborts and sync fails
// honestly instead of OOMing Calendar.
constexpr qint64 kMaxBodyBytes = 64LL * 1024 * 1024;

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

// Hrefs in a multistatus body are server-supplied, and the
// principal / calendar-home / calendar / event hrefs parsed
// here become targets of later authenticated requests (and are
// stored across syncs). Accept only hrefs on the origin that
// was actually contacted (security batch436): a hostile or
// compromised server naming another host would otherwise be
// offered the account password on that host's auth challenge
// and receive event PUT bodies / DELETEs — the same leak the
// cross-host redirect auth-strip already prevents. Real
// CalDAV servers return same-origin hrefs for all of these.
// Userinfo and fragment are stripped so embedded credentials
// are never stored or replayed. Returns "" when refused.
QString sameOriginHref(const QUrl& base, const QString& value) {
    QUrl url = base.resolved(QUrl(value));
    if (!url.isValid() || url.host().isEmpty()
        || url.scheme().compare(base.scheme(), Qt::CaseInsensitive) != 0
        || url.host().compare(base.host(), Qt::CaseInsensitive) != 0)
        return QString();
    const int defaultPort =
        base.scheme() == QStringLiteral("https") ? 443 : 80;
    if (url.port(defaultPort) != base.port(defaultPort))
        return QString();
    url.setUserInfo(QString());
    url.setFragment(QString());
    return url.toString();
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
            [](QNetworkReply* reply, QAuthenticator* auth) {
                // Answer the challenge once per request, with the
                // credentials snapshotted when the request was sent
                // (a mid-flight account change must not leak the new
                // password to the old server, or vice versa). A
                // second challenge means the credentials were
                // refused: leave it unanswered so Qt surfaces the 401.
                if (reply->property("glassAuthTried").toBool()) return;
                const QString user =
                    reply->property("glassAuthUser").toString();
                if (user.isEmpty()) return; // nothing to answer with
                reply->setProperty("glassAuthTried", true);
                auth->setUser(user);
                auth->setPassword(
                    reply->property("glassAuthPassword").toString());
            });
    // Deliberately no proxyAuthenticationRequired handler: the
    // CalDAV password must never be offered to a proxy. A 407 is
    // surfaced as its own error below.
}

namespace {
// Retry-After is either delay-seconds or an HTTP-date. Returns
// milliseconds to wait, or -1 when absent/unparseable.
qint64 retryAfterMs(const QNetworkReply* reply) {
    const QString value = QString::fromLatin1(
        reply->rawHeader("Retry-After")).trimmed();
    if (value.isEmpty()) return -1;
    bool ok = false;
    const qint64 seconds = value.toLongLong(&ok);
    if (ok) return qMax<qint64>(0, seconds) * 1000;
    const QDateTime when = QDateTime::fromString(value, Qt::RFC2822Date);
    if (when.isValid())
        return qMax<qint64>(0, QDateTime::currentDateTimeUtc().msecsTo(
                                   when.toUTC()));
    return -1;
}
bool isOfflineClass(QNetworkReply::NetworkError e) {
    return e == QNetworkReply::HostNotFoundError
        || e == QNetworkReply::ConnectionRefusedError
        || e == QNetworkReply::TimeoutError
        || e == QNetworkReply::NetworkSessionFailedError
        || e == QNetworkReply::TemporaryNetworkFailureError
        || e == QNetworkReply::ProxyConnectionRefusedError
        || e == QNetworkReply::ProxyNotFoundError
        || e == QNetworkReply::ProxyTimeoutError;
}
} // namespace

void CalDavClient::request(const QByteArray& method, const QUrl& url,
                           const QByteArray& body,
                           const QByteArray& contentType, int depth,
                           const QMap<QByteArray, QByteArray>& headers,
                           Callback cb) {
    ++m_inFlight; // one logical request, however many attempts
    requestAttempt(method, url, body, contentType, depth, headers, 1, 0,
                   false,
                   [this, cb](const Response& r) {
                       --m_inFlight;
                       if (cb) cb(r);
                   });
}

void CalDavClient::requestAttempt(const QByteArray& method, const QUrl& url,
                                  const QByteArray& body,
                                  const QByteArray& contentType, int depth,
                                  const QMap<QByteArray, QByteArray>& headers,
                                  int attempt, int redirects, bool stripAuth,
                                  Callback cb) {
    QNetworkRequest req(url);
    req.setTransferTimeout(30000);
    // Manual redirects: Qt's automatic policy converts a redirected
    // PUT/DELETE to GET, so a 302 to a login page can end in a 200
    // that looks like a stored event. We follow only redirects
    // that preserve the request (read-only verbs, or 307/308).
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::ManualRedirectPolicy);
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
    // Snapshot credentials for this attempt (see the auth handler).
    // After a cross-host redirect they are stripped: the password
    // must not be offered to a different server.
    reply->setProperty("glassAuthUser", stripAuth ? QString() : m_user);
    reply->setProperty("glassAuthPassword",
                       stripAuth ? QString() : m_password);
    connect(reply, &QNetworkReply::downloadProgress, reply,
            [reply](qint64 received, qint64) {
                if (received > kMaxBodyBytes
                    && !reply->property("glassBodyTooLarge").toBool()) {
                    reply->setProperty("glassBodyTooLarge", true);
                    reply->abort();
                }
            });
    connect(reply, &QNetworkReply::sslErrors, reply,
            [reply](const QList<QSslError>& errors) {
                // Never ignore: record the first problem and abort so
                // the finished handler reports it verbatim.
                if (!errors.isEmpty())
                    reply->setProperty("glassSslError",
                                       errors.first().errorString());
                reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb, url, method, body, contentType, depth,
             headers, attempt, redirects, stripAuth]() {
        Response r;
        r.attempts = attempt;
        r.status = reply->attribute(
                        QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool tooLarge =
            reply->property("glassBodyTooLarge").toBool();
        // Never retain an oversized body; the size recheck covers
        // replies whose progress signal never fired.
        r.body = tooLarge ? QByteArray() : reply->readAll();
        const bool bodyTooLarge = tooLarge
            || r.body.size() > kMaxBodyBytes;
        if (bodyTooLarge) r.body.clear();
        r.etag = normalizeEtag(QString::fromLatin1(
            reply->rawHeader("ETag")));
        const QString ssl = reply->property("glassSslError").toString();
        const QNetworkReply::NetworkError netErr = reply->error();
        const qint64 retryAfter = retryAfterMs(reply);
        const QString location = QString::fromLatin1(
            reply->rawHeader("Location"));
        const QString wwwAuth = QString::fromLatin1(
            reply->rawHeader("WWW-Authenticate"));
        reply->deleteLater();

        if (bodyTooLarge) {
            // Not a redirect/retry candidate: re-asking would
            // stream the same oversized body again.
            r.error = QStringLiteral(
                "The server at %1 sent a response too large to "
                "sync (over %2 MiB). Nothing was changed — check "
                "the server address.")
                          .arg(url.host())
                          .arg(kMaxBodyBytes / (1024 * 1024));
            if (cb) cb(r);
            return;
        }
        const bool readOnlyVerb = method == "GET" || method == "PROPFIND"
            || method == "REPORT" || method == "HEAD"
            || method == "OPTIONS";
        if (r.status >= 300 && r.status < 400 && !location.isEmpty()
            && ssl.isEmpty() && redirects < 5
            && (readOnlyVerb || r.status == 307 || r.status == 308)) {
            const QUrl target = url.resolved(QUrl(location));
            const bool downgrade =
                url.scheme() == QStringLiteral("https")
                && target.scheme() == QStringLiteral("http");
            if (target.isValid() && !target.host().isEmpty()
                && !downgrade) {
                const bool crossHost =
                    target.host().toLower() != url.host().toLower();
                requestAttempt(method, target, body, contentType, depth,
                               headers, attempt, redirects + 1,
                               stripAuth || crossHost, cb);
                return;
            }
        }
        if (redirects > 0) r.finalUrl = url.toString();

        // Retry transient failures with backoff, but only when
        // repeating cannot overwrite someone else's change:
        // read-only verbs always; PUT/DELETE only behind an
        // If-Match / If-None-Match precondition (a repeat then
        // 412s instead of clobbering). Auth, conflict and TLS
        // failures are never retried — they will not heal, and
        // retrying bad credentials risks account lockout.
        const bool readOnly = readOnlyVerb;
        const bool guarded = headers.contains("If-Match")
            || headers.contains("If-None-Match");
        const bool transientStatus = r.status == 429 || r.status == 502
            || r.status == 503 || r.status == 504;
        const bool transientNet = r.status == 0 && ssl.isEmpty()
            && isOfflineClass(netErr);
        if (attempt < 3 && (readOnly || guarded)
            && (transientStatus || transientNet)) {
            // Honour Retry-After; if the server asks for longer
            // than we will block a sync, fail honestly instead of
            // retrying early against its instruction.
            if (retryAfter <= 30000) {
                qint64 delay = retryAfter >= 0
                    ? retryAfter
                    : (attempt == 1 ? 1000 : 3000)
                          + QRandomGenerator::global()->bounded(250);
                QTimer::singleShot(int(delay), this,
                                   [this, method, url, body, contentType,
                                    depth, headers, attempt, redirects,
                                    stripAuth, cb]() {
                    requestAttempt(method, url, body, contentType, depth,
                                   headers, attempt + 1, redirects,
                                   stripAuth, cb);
                });
                return;
            }
        }

        if (!ssl.isEmpty()) {
            r.error = QStringLiteral("TLS certificate problem at %1: %2. "
                                     "The connection was refused.")
                          .arg(url.host(), ssl);
        } else if (r.status == 401) {
            r.authFailed = true;
            r.error = wwwAuth.contains(QStringLiteral("Bearer"),
                                       Qt::CaseInsensitive)
                ? QStringLiteral(
                      "The server at %1 wants OAuth sign-in (Bearer "
                      "token), which Calendar does not support yet — "
                      "a username/password will not work there.")
                      .arg(url.host())
                : QStringLiteral(
                      "The server refused the username or password "
                      "(HTTP 401). Check the account details — app "
                      "passwords are required by some providers.");
        } else if (r.status == 403) {
            r.authFailed = true;
            r.error = QStringLiteral(
                "The server forbids this request (HTTP 403) for %1. "
                "The account may lack access to this calendar, or it "
                "may be read-only; this is not necessarily a wrong "
                "password.").arg(url.toString());
        } else if (r.status == 407) {
            r.authFailed = true;
            r.error = QStringLiteral(
                "A proxy demands authentication (HTTP 407) before "
                "reaching %1. Calendar does not send your CalDAV "
                "password to proxies.").arg(url.host());
        } else if (r.status == 412) {
            r.error = QStringLiteral(
                "The server copy changed since the last sync "
                "(HTTP 412 precondition failed).");
        } else if (r.status == 429 || r.status == 503) {
            r.error = QStringLiteral(
                "The server is rate-limiting or temporarily "
                "unavailable (HTTP %1)%2. Nothing was changed; "
                "try syncing again later.")
                          .arg(r.status)
                          .arg(retryAfter > 0
                                   ? QStringLiteral(" and asked to wait "
                                                    "%1 s")
                                         .arg(retryAfter / 1000)
                                   : QString());
        } else if (r.status >= 300 && r.status < 400) {
            // A redirect Qt did not follow (common for PUT/DELETE
            // to a login page) is NOT success: treating it as one
            // would clear dirty flags for data never stored.
            r.error = QStringLiteral(
                "The server redirected %1 %2 (HTTP %3%4) instead of "
                "answering it. Nothing was changed — check the "
                "server address.")
                          .arg(QString::fromLatin1(method),
                               url.toString()).arg(r.status)
                          .arg(location.isEmpty()
                                   ? QString()
                                   : QStringLiteral(" to ") + location);
        } else if (r.status >= 400) {
            r.error = QStringLiteral("The server answered HTTP %1 for %2.")
                          .arg(r.status).arg(url.toString());
        } else if (netErr != QNetworkReply::NoError && r.status == 0) {
            r.offline = isOfflineClass(netErr);
            r.error = r.offline
                ? QStringLiteral("Could not reach %1. You appear to "
                                 "be offline or the server is down; "
                                 "nothing was changed.")
                      .arg(url.host())
                : QStringLiteral("Network error talking to %1 "
                                 "(error %2).")
                      .arg(url.host()).arg(int(netErr));
        } else if (r.status == 0) {
            r.error = QStringLiteral(
                "No answer from %1; nothing was changed.")
                          .arg(url.host());
        }
        if (cb) cb(r);
    });
}

QList<CalDavClient::DavResource> CalDavClient::parseMultistatus(
    const QByteArray& body, const QUrl& base, bool* ok) {
    QList<DavResource> out;
    QXmlStreamReader xml(body);
    DavResource* cur = nullptr;
    QStringList path; // element local-names inside <response>
    QString text;
    bool sawMultistatus = false;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString name = localName(xml.name());
            const QString ns = xml.namespaceUri().toString();
            if (name == QStringLiteral("multistatus")
                && ns == QLatin1String(kDavNs))
                sawMultistatus = true;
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
                const QString resolved = sameOriginHref(base, value);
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
    if (ok)
        *ok = sawMultistatus && !xml.hasError();
    return out;
}

void CalDavClient::propfind(
    const QUrl& url, int depth, const QByteArray& propsXml,
    std::function<void(const Response&, const QList<DavResource>&)> cb) {
    request("PROPFIND", url, propfindBody(propsXml),
            "application/xml; charset=utf-8", depth, {},
            [url, cb](const Response& r) {
                QList<DavResource> resources;
                if (r.status == 207) {
                    bool parsed = false;
                    const QUrl base = r.finalUrl.isEmpty()
                        ? url : QUrl(r.finalUrl);
                    resources = parseMultistatus(r.body, base, &parsed);
                    if (!parsed) {
                        // A 207 whose body is not a DAV multistatus
                        // (proxy/login page, truncation) must fail
                        // loudly, not read as "nothing there".
                        Response bad = r;
                        bad.error = QStringLiteral(
                            "The server at %1 answered PROPFIND with "
                            "something that is not a CalDAV response. "
                            "Check the server address — it should "
                            "point at the CalDAV service, not a web "
                            "page.").arg(url.host());
                        cb(bad, {});
                        return;
                    }
                }
                cb(r, resources);
            });
}

void CalDavClient::fetchEtag(const QUrl& url, Callback cb) {
    propfind(url, 0, QByteArrayLiteral("<D:getetag/>"),
             [cb](const Response& r,
                  const QList<DavResource>& resources) {
                 Response out = r;
                 if (r.status == 207 && !resources.isEmpty())
                     out.etag = resources.first().etag;
                 cb(out);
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
    auto listHome = std::make_shared<std::function<void(const QUrl&, int)>>();
    auto finish = [cb, state]() { cb(*state); };

    *listHome = [this, state, finish, tryStart, starts](const QUrl& home,
                                                        int startIndex) {
        propfind(home, 1, kDiscoveryProps(),
                 [state, finish, tryStart, starts, home, startIndex](
                     const Response& r, const QList<DavResource>& resources) {
            QList<CalDavClient::DavResource> calendars;
            for (const auto& res : resources)
                // A calendar whose href was refused (foreign
                // origin, batch436) has no usable target; do
                // not hand the backend an empty-href calendar.
                if (holdsEvents(res) && !res.href.isEmpty())
                    calendars << res;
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
            state->authFailed = r.authFailed;
            // Auth/offline will not heal at the next candidate;
            // anything else (a home that 404s, an empty home) may.
            if (r.offline || r.authFailed) { finish(); return; }
            (*tryStart)(startIndex + 1);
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
                    state->authFailed = r.authFailed;
                    // Wrong credentials / offline will not heal by
                    // trying the next candidate URL.
                    if (r.offline || r.authFailed) {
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
                (*listHome)(QUrl(self.calendarHomeHref), i);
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
                        (*listHome)(QUrl(principals.first().calendarHomeHref), i);
                        return;
                    }
                    state->error = r2.error.isEmpty()
                        ? QStringLiteral("The server named a principal "
                                         "but no calendar home set; "
                                         "discovery cannot continue.")
                        : r2.error;
                    state->offline = r2.offline;
                    state->authFailed = r2.authFailed;
                    if (r2.offline || r2.authFailed) { finish(); return; }
                    (*tryStart)(i + 1);
                });
                return;
            }
            // No principal advertised: maybe this URL is the home.
            (*listHome)(start, i);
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
