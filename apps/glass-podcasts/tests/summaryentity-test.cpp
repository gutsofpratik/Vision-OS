// Backend batch723: episode summaries are HTML (RSS description /
// Atom summary), commonly double-encoded: the XML layer decodes
// &lt;p&gt; to <p> and &amp;amp; to &amp;, or CDATA carries the
// HTML verbatim. stripHtml removed the tags but left the HTML
// entities, so episodes read "Tom &amp; Jerry&nbsp;— it&#8217;s
// &quot;great&quot;" in the list. Decode entities once, after tag
// stripping (so a literal &lt;b&gt; mention survives as text),
// leave unknown/invalid entities verbatim, and never split a
// surrogate pair at the 280-char cap. Harness NOT VM.
#include "backend.h"
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) ++failures;
}
static bool waitUntil(const std::function<bool()>& pred, int ms) {
    QTimer t; t.setSingleShot(true); t.start(ms);
    while (!pred() && t.isActive())
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return pred();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(
        QStringLiteral("glass-podcasts-test723"));

    QString longSummary = QString(279, QLatin1Char('a'))
        + QString::fromUtf8("\xF0\x9F\x8E\x99") // microphone, 2 UTF-16 units
        + QStringLiteral(" tail tail tail");
    const QByteArray rss = QByteArrayLiteral(
        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel>"
        "<title>Entity Show</title>"
        "<item><title>One</title><description><![CDATA["
        "<p>Tom &amp; Jerry&nbsp;\xE2\x80\x94&nbsp;it&#8217;s "
        "&quot;great&quot; &hellip;</p>"
        "]]></description></item>"
        "<item><title>Two</title><description>"
        "&lt;p&gt;Fish &amp;amp; Chips&lt;/p&gt;"
        "</description></item>"
        "<item><title>Three</title><description><![CDATA["
        "<p>Use &lt;b&gt; for bold</p>"
        "]]></description></item>"
        "<item><title>Four</title><description><![CDATA["
        "&amp;amp; stays single-pass"
        "]]></description></item>"
        "<item><title>Five</title><description><![CDATA["
        "&bogus; &#xZZ; &#0; &#xD800; A &amp; B"
        "]]></description></item>"
        "<item><title>Six</title><description><![CDATA["
        "it&#x2019;s &#169; 2026 &apos;ok&apos;"
        "]]></description></item>"
        "<item><title>Seven</title><description><![CDATA[")
        + longSummary.toUtf8()
        + QByteArrayLiteral(
        "]]></description></item>"
        "<item><title>Eight</title>"
        "<description>Plain &lt;i&gt;summary&lt;/i&gt; here</description>"
        "</item>"
        "</channel></rss>");

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) return 2;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = server.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, [s, rss] {
            const QByteArray req = s->readAll();
            if (!req.contains("\r\n\r\n")) return;
            s->write("HTTP/1.1 200 OK\r\nContent-Type: application/rss+xml\r\n"
                     "Content-Length: " + QByteArray::number(rss.size())
                     + "\r\nConnection: close\r\n\r\n" + rss);
            s->disconnectFromHost();
        });
    });
    const QString base = QStringLiteral("http://127.0.0.1:%1")
                             .arg(server.serverPort());

    PodcastsBackend b;
    b.openFeed(base + QStringLiteral("/feed.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000), "fetch finishes");
    check(b.episodes().size() == 8, "eight episodes");
    if (b.episodes().size() == 8) {
        auto summary = [&](int i) {
            return b.episodes().at(i).toMap()
                .value(QStringLiteral("summary")).toString();
        };
        check(summary(0) == QString::fromUtf8(
                  "Tom & Jerry \xE2\x80\x94 it\xE2\x80\x99s "
                  "\"great\" \xE2\x80\xA6"),
              "cdata html entities decoded");
        check(summary(1) == QStringLiteral("Fish & Chips"),
              "double-encoded html entities decoded");
        check(summary(2) == QStringLiteral("Use <b> for bold"),
              "literal tag mention survives as text");
        check(summary(3) == QStringLiteral("&amp; stays single-pass"),
              "entity decoding is single-pass");
        check(summary(4) == QStringLiteral(
                  "&bogus; &#xZZ; &#0; &#xD800; A & B"),
              "unknown/invalid entities verbatim, valid amp decoded");
        check(summary(5) == QString::fromUtf8(
                  "it\xE2\x80\x99s \xC2\xA9 2026 'ok'"),
              "hex/decimal/apos entities decoded");
        const QString seven = summary(6);
        check(seven.size() == 280
                  && seven.endsWith(QString::fromUtf8("\xE2\x80\xA6"))
                  && !seven.at(seven.size() - 2).isHighSurrogate(),
              "280 cap does not split surrogate pair");
        check(summary(7) == QStringLiteral("Plain summary here"),
              "plain summary tags still stripped");
    }

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
