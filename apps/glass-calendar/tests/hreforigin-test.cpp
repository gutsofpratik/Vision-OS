// Harness: CalDAV multistatus href origin (security batch436).
// Hrefs in a 207 body are server-supplied and later become the
// targets of authenticated PROPFIND/REPORT/PUT/DELETE requests
// (principal, calendar-home, calendar and event hrefs are stored
// and reused across syncs). A hostile or compromised server must
// not name a different origin: that would offer the account
// password to the named host on its auth challenge and send
// event bodies / DELETEs there. Same-origin hrefs (the only
// shape real CalDAV servers return for these) pass unchanged.
#include "caldav.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}

static QByteArray body(const QString& href, const QString& principal,
                       const QString& home) {
    return QStringLiteral(
               "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
               "<D:multistatus xmlns:D=\"DAV:\" "
               "xmlns:C=\"urn:ietf:params:xml:ns:caldav\">"
               "<D:response><D:href>%1</D:href><D:propstat><D:prop>"
               "<D:displayname>Work</D:displayname>"
               "<D:current-user-principal><D:href>%2</D:href>"
               "</D:current-user-principal>"
               "<C:calendar-home-set><D:href>%3</D:href>"
               "</C:calendar-home-set>"
               "<D:resourcetype><C:calendar/></D:resourcetype>"
               "</D:prop><D:status>HTTP/1.1 200 OK</D:status>"
               "</D:propstat></D:response></D:multistatus>")
        .arg(href, principal, home)
        .toUtf8();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const QUrl base(QStringLiteral("https://dav.example.com/dav/cal/"));

    auto parse = [&](const QString& href, const QString& principal,
                     const QString& home) {
        bool ok = false;
        auto out = CalDavClient::parseMultistatus(
            body(href, principal, home), base, &ok);
        check(ok && out.size() == 1, "multistatus parses: " + href);
        return out.isEmpty() ? CalDavClient::DavResource() : out.first();
    };

    // Normal same-origin shapes pass unchanged.
    auto r = parse(QStringLiteral("/dav/cal/work/"),
                   QStringLiteral("/dav/principals/me/"),
                   QStringLiteral("/dav/cal/"));
    check(r.href == QStringLiteral("https://dav.example.com/dav/cal/work/"),
          "relative href resolved same-origin: " + r.href);
    check(r.principalHref
              == QStringLiteral("https://dav.example.com/dav/principals/me/"),
          "relative principal href kept: " + r.principalHref);
    check(r.calendarHomeHref
              == QStringLiteral("https://dav.example.com/dav/cal/"),
          "relative calendar-home href kept: " + r.calendarHomeHref);
    check(r.isCalendar && r.displayName == QStringLiteral("Work"),
          "calendar/displayname still parsed");

    r = parse(QStringLiteral("https://dav.example.com:443/dav/cal/work/"),
              QStringLiteral("https://DAV.EXAMPLE.COM/dav/principals/me/"),
              QStringLiteral("//dav.example.com/dav/cal/"));
    check(!r.href.isEmpty(), "explicit default port kept: " + r.href);
    check(!r.principalHref.isEmpty(),
          "host case-insensitive kept: " + r.principalHref);
    check(!r.calendarHomeHref.isEmpty(),
          "scheme-relative same host kept: " + r.calendarHomeHref);

    // Foreign origins are refused, field by field.
    r = parse(QStringLiteral("https://evil.example.net/dav/cal/work/"),
              QStringLiteral("https://evil.example.net/principals/me/"),
              QStringLiteral("https://evil.example.net/cal/"));
    check(r.href.isEmpty(), "cross-host href refused: " + r.href);
    check(r.principalHref.isEmpty(),
          "cross-host principal href refused: " + r.principalHref);
    check(r.calendarHomeHref.isEmpty(),
          "cross-host calendar-home href refused: " + r.calendarHomeHref);

    r = parse(QStringLiteral("http://dav.example.com/dav/cal/work/"),
              QStringLiteral("https://dav.example.com:8443/principals/me/"),
              QStringLiteral("file:///etc/passwd"));
    check(r.href.isEmpty(), "https->http downgrade href refused: " + r.href);
    check(r.principalHref.isEmpty(),
          "different-port principal href refused: " + r.principalHref);
    check(r.calendarHomeHref.isEmpty(),
          "file: calendar-home href refused: " + r.calendarHomeHref);

    // Userinfo must not smuggle a foreign host, and credentials
    // embedded in a same-host href are never stored/reused.
    r = parse(QStringLiteral("https://dav.example.com@evil.example.net/x/"),
              QStringLiteral("https://me:secret@dav.example.com/principals/"),
              QStringLiteral("/dav/cal/#frag"));
    check(r.href.isEmpty(), "userinfo-smuggled host refused: " + r.href);
    check(r.principalHref
              == QStringLiteral("https://dav.example.com/principals/"),
          "same-host userinfo stripped: " + r.principalHref);
    check(r.calendarHomeHref
              == QStringLiteral("https://dav.example.com/dav/cal/"),
          "fragment stripped: " + r.calendarHomeHref);

    if (failures)
        std::printf("FAILURES %d/%d\n", failures, checks);
    else
        std::printf("ALL PASS %d checks\n", checks);
    return failures ? 1 : 0;
}
