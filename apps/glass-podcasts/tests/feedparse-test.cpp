// Backend batch538: episode link/date/title parsing. Atom entries
// carry several <link> elements (alternate/self/enclosure); the old
// parser let the last one win, so "Open page" opened the feed itself
// (rel=self) and the enclosure never became audio. Relative link /
// enclosure URLs were stored raw, so openLink() saw no http(s)
// scheme and the visible button silently did nothing; non-http
// absolute URLs likewise showed a dead button. An RSS <image><title>
// before the channel <title> hijacked the feed title, and an Atom
// <updated> before <published> won the date. Harness NOT VM.
// Backend batch1003: enclosure type was ignored -- an image
// (cover) enclosure became the episode "audio" (RSS last-wins,
// Atom first-wins), so Open audio opened the cover and the real
// episode file was lost. Typed audio now beats untyped, which
// beats video, and image/text enclosures are never audio.
// Backend batch868: an episode whose only notes live in
// <content:encoded> (WordPress-style feeds), Atom <content>, or
// <itunes:subtitle> showed no summary at all, and an empty
// <description> blocked every fallback. Description/summary wins
// when non-empty regardless of order; content, then subtitle, are
// fallbacks; an all-empty episode carries no summary key.
// Harness NOT VM.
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
    QCoreApplication::setApplicationName(QStringLiteral("glass-podcasts-test538"));

    const QByteArray atom = QByteArrayLiteral(
        "<?xml version=\"1.0\"?>"
        "<feed xmlns=\"http://www.w3.org/2005/Atom\">"
        "<title>Atom Show</title>"
        "<entry><title>Ep One</title>"
        "<link rel=\"alternate\" href=\"/ep1\"/>"
        "<link rel=\"self\" href=\"https://example.com/feeds/show.xml\"/>"
        "<link rel=\"enclosure\" href=\"ep1.mp3\"/>"
        "<updated>2026-01-03T00:00:00Z</updated>"
        "<published>2026-01-02T00:00:00Z</published>"
        "<summary>First &lt;b&gt;ep&lt;/b&gt;</summary></entry>"
        "<entry><title>Ep Two</title>"
        "<link rel=\"alternate\" href=\"javascript:alert(1)\"/>"
        "<enclosure url=\"file:///etc/passwd\"/></entry>"
        "<entry><title>Ep Three</title>"
        "<content type=\"html\">&lt;p&gt;Atom body notes&lt;/p&gt;</content>"
        "</entry>"
        "</feed>");
    const QByteArray rss = QByteArrayLiteral(
        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel>"
        "<image><title>Logo Alt</title><url>/logo.png</url></image>"
        "<title>RSS Show</title>"
        "<item><title>RSS Ep</title><link>ep9</link>"
        "<enclosure url=\"../audio/ep9.mp3\"/>"
        "<pubDate>Fri, 02 Jan 2026 00:00:00 GMT</pubDate>"
        "<description>Hello</description></item>"
        "</channel></rss>");
    // Backend batch618: extension-namespace elements share local
    // names with core RSS fields (itunes:title/summary/subtitle).
    // Core title/description must win regardless of element order;
    // extension values are only a fallback when core is absent or
    // empty, so a feed carrying only itunes fields still lists.
    const QByteArray ns = QByteArrayLiteral(
        "<?xml version=\"1.0\"?>"
        "<rss version=\"2.0\" "
        "xmlns:itunes=\"http://www.itunes.com/dtds/podcast-1.0.dtd\">"
        "<channel>"
        "<itunes:title>Extension Show</itunes:title>"
        "<title>Core Show</title>"
        "<item><title>Core Ep</title>"
        "<itunes:title>Extension Ep</itunes:title>"
        "<itunes:summary>Extension summary</itunes:summary>"
        "<description>Core summary</description></item>"
        "<item><itunes:title>Only Extension Ep</itunes:title>"
        "<itunes:summary>Only extension summary</itunes:summary>"
        "</item>"
        "<item><itunes:title>Fallback Ep</itunes:title><title></title>"
        "<description></description>"
        "<itunes:summary>Fallback summary</itunes:summary></item>"
        "<item><title>Empty First Ep</title>"
        "<description></description>"
        "<description>Real summary</description></item>"
        "</channel></rss>");
    const QByteArray contentFeed = QByteArrayLiteral(
        "<?xml version=\"1.0\"?>"
        "<rss version=\"2.0\" "
        "xmlns:content=\"http://purl.org/rss/1.0/modules/content/\" "
        "xmlns:itunes=\"http://www.itunes.com/dtds/podcast-1.0.dtd\">"
        "<channel><title>Content Show</title>"
        "<item><title>Empty Desc</title><description></description>"
        "<content:encoded><![CDATA[<p>Full notes here</p>]]>"
        "</content:encoded></item>"
        "<item><title>Content First</title>"
        "<content:encoded><![CDATA[<p>Long body</p>]]></content:encoded>"
        "<description>Short desc</description></item>"
        "<item><title>Subtitle Only</title>"
        "<itunes:subtitle>A short subtitle</itunes:subtitle></item>"
        "<item><title>Subtitle First</title>"
        "<itunes:subtitle>Sub loses</itunes:subtitle>"
        "<description>Desc wins</description></item>"
        "<item><title>All Empty</title><description>   </description>"
        "<content:encoded><![CDATA[<p> </p>]]></content:encoded></item>"
        "</channel></rss>");
    const QByteArray typed = QByteArrayLiteral(
        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel>"
        "<title>Typed Show</title>"
        "<item><title>Audio Then Cover</title>"
        "<enclosure url=\"a1.mp3\" type=\"audio/mpeg\"/>"
        "<enclosure url=\"cover1.jpg\" type=\"image/jpeg\"/></item>"
        "<item><title>Cover Then Audio</title>"
        "<enclosure url=\"cover2.jpg\" type=\"image/jpeg\"/>"
        "<enclosure url=\"a2.mp3\" type=\"audio/mpeg\"/></item>"
        "<item><title>Cover Only</title>"
        "<enclosure url=\"cover3.jpg\" type=\"image/jpeg\"/></item>"
        "<item><title>Untyped Then Typed</title>"
        "<enclosure url=\"guess.bin\"/>"
        "<enclosure url=\"a4.mp3\" type=\"audio/mpeg\"/></item>"
        "<item><title>Typed Then Untyped</title>"
        "<enclosure url=\"a5.mp3\" type=\"Audio/MPEG; codecs=mp3\"/>"
        "<enclosure url=\"guess5.bin\"/></item>"
        "<item><title>Two Audios</title>"
        "<enclosure url=\"a6.mp3\" type=\"audio/mpeg\"/>"
        "<enclosure url=\"a6-alt.m4a\" type=\"audio/x-m4a\"/></item>"
        "<item><title>Video Only</title>"
        "<enclosure url=\"v7.mp4\" type=\"video/mp4\"/></item>"
        "<item><title>Video Then Audio</title>"
        "<enclosure url=\"v8.mp4\" type=\"video/mp4\"/>"
        "<enclosure url=\"a8.mp3\" type=\"audio/mpeg\"/></item>"
        "</channel></rss>");
    const QByteArray typedAtom = QByteArrayLiteral(
        "<?xml version=\"1.0\"?>"
        "<feed xmlns=\"http://www.w3.org/2005/Atom\">"
        "<title>Typed Atom</title>"
        "<entry><title>Cover Link First</title>"
        "<link rel=\"enclosure\" href=\"cover.jpg\" type=\"image/jpeg\"/>"
        "<link rel=\"enclosure\" href=\"ep.mp3\" type=\"audio/mpeg\"/>"
        "</entry></feed>");
    // Backend batch1103: feeds whose only episode date is Dublin
    // Core <dc:date> (the RSS 1.0 standard, also emitted by
    // RSS 2.0 generators) showed no date at all -- the parser
    // matched pubDate/published/updated only, and dc:date's local
    // name is plain "date". dc:date is a publication date, so it
    // fills in under pubDate/published (which win in any order)
    // and over <updated>; dcterms:date is the same element in the
    // newer namespace. A <date> in any other (or no) namespace is
    // not a date the feed stated in a vocabulary we read.
    const QByteArray dc = QByteArrayLiteral(
        "<?xml version=\"1.0\"?>"
        "<rss version=\"2.0\" "
        "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
        "xmlns:dcterms=\"http://purl.org/dc/terms/\" "
        "xmlns:x=\"https://example.com/x/\">"
        "<channel><title>DC Show</title>"
        "<item><title>DC Only</title>"
        "<dc:date>2026-01-04T00:00:00Z</dc:date></item>"
        "<item><title>DC Then Pub</title>"
        "<dc:date>2026-01-04T00:00:00Z</dc:date>"
        "<pubDate>Fri, 02 Jan 2026 00:00:00 GMT</pubDate></item>"
        "<item><title>DC Over Updated</title>"
        "<updated>2026-01-05T00:00:00Z</updated>"
        "<dc:date>2026-01-04T00:00:00Z</dc:date></item>"
        "<item><title>Terms Only</title>"
        "<dcterms:date>2026-01-06T00:00:00Z</dcterms:date></item>"
        "<item><title>Empty Then Real</title>"
        "<dc:date></dc:date>"
        "<dc:date>2026-01-07T00:00:00Z</dc:date></item>"
        "<item><title>Foreign Date</title>"
        "<x:date>2026-01-08T00:00:00Z</x:date>"
        "<date>2026-01-09T00:00:00Z</date></item>"
        "</channel></rss>");

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) return 2;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = server.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead,
                         [s, atom, rss, ns, contentFeed, typed,
                          typedAtom] {
            const QByteArray req = s->readAll();
            if (!req.contains("\r\n\r\n")) return;
            const QByteArray& body = req.contains("/typedatom")
                ? typedAtom
                : req.contains("/typed") ? typed
                : req.contains("/content") ? contentFeed
                : req.contains("/ns") ? ns
        QObject::connect(s, &QTcpSocket::readyRead, [s, atom, rss, dc] {
            const QByteArray req = s->readAll();
            if (!req.contains("\r\n\r\n")) return;
            const QByteArray& body = req.contains("/dc") ? dc
                : req.contains("/rss") ? rss : atom;
            s->write("HTTP/1.1 200 OK\r\nContent-Type: application/rss+xml\r\n"
                     "Content-Length: " + QByteArray::number(body.size())
                     + "\r\nConnection: close\r\n\r\n" + body);
            s->disconnectFromHost();
        });
    });
    const QString base = QStringLiteral("http://127.0.0.1:%1")
                             .arg(server.serverPort());

    PodcastsBackend b;
    b.openFeed(base + QStringLiteral("/feeds/show.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000), "atom fetch finishes");
    check(b.feedTitle() == QStringLiteral("Atom Show"), "atom feed title");
    check(b.episodes().size() == 3, "atom three episodes");
    if (b.episodes().size() == 3) {
        const QVariantMap e1 = b.episodes().at(0).toMap();
        const QVariantMap e2 = b.episodes().at(1).toMap();
        check(e1.value(QStringLiteral("link")).toString()
                  == base + QStringLiteral("/ep1"),
              "atom alternate link wins over self, resolved absolute");
        check(e1.value(QStringLiteral("audio")).toString()
                  == base + QStringLiteral("/feeds/ep1.mp3"),
              "atom enclosure link becomes audio, resolved relative");
        check(e1.value(QStringLiteral("date")).toString()
                  == QStringLiteral("2026-01-02T00:00:00Z"),
              "atom published wins over earlier updated");
        check(!e2.contains(QStringLiteral("link"))
                  && !e2.contains(QStringLiteral("audio")),
              "non-http link/enclosure dropped, no dead button");
        check(b.episodes().at(2).toMap()
                      .value(QStringLiteral("summary")).toString()
                  == QStringLiteral("Atom body notes"),
              "batch868 atom content is summary fallback");
    }

    b.openFeed(base + QStringLiteral("/rss/feed.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000), "rss fetch finishes");
    check(b.feedTitle() == QStringLiteral("RSS Show"),
          "rss channel title wins over image title");
    check(b.episodes().size() == 1, "rss one episode");
    if (b.episodes().size() == 1) {
        const QVariantMap e = b.episodes().at(0).toMap();
        check(e.value(QStringLiteral("link")).toString()
                  == base + QStringLiteral("/rss/ep9"),
              "rss relative link resolved against feed url");
        check(e.value(QStringLiteral("audio")).toString()
                  == base + QStringLiteral("/audio/ep9.mp3"),
              "rss relative enclosure resolved against feed url");
        check(e.value(QStringLiteral("date")).toString()
                  .startsWith(QStringLiteral("Fri, 02 Jan 2026")),
              "rss pubDate kept");
    }

    b.openFeed(base + QStringLiteral("/ns/feed.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000), "ns fetch finishes");
    check(b.feedTitle() == QStringLiteral("Core Show"),
          "core channel title wins over earlier itunes:title");
    check(b.episodes().size() == 4, "ns four episodes kept");
    if (b.episodes().size() == 4) {
        const QVariantMap n1 = b.episodes().at(0).toMap();
        const QVariantMap n2 = b.episodes().at(1).toMap();
        const QVariantMap n3 = b.episodes().at(2).toMap();
        const QVariantMap n4 = b.episodes().at(3).toMap();
        check(n1.value(QStringLiteral("title")).toString()
                  == QStringLiteral("Core Ep"),
              "core episode title wins over later itunes:title");
        check(n1.value(QStringLiteral("summary")).toString()
                  == QStringLiteral("Core summary"),
              "core description wins over earlier itunes:summary");
        check(n2.value(QStringLiteral("title")).toString()
                  == QStringLiteral("Only Extension Ep")
                  && n2.value(QStringLiteral("summary")).toString()
                      == QStringLiteral("Only extension summary"),
              "itunes-only episode kept via fallback");
        check(n3.value(QStringLiteral("title")).toString()
                  == QStringLiteral("Fallback Ep")
                  && n3.value(QStringLiteral("summary")).toString()
                      == QStringLiteral("Fallback summary"),
              "empty core title/description fall back to itunes");
        check(n4.value(QStringLiteral("summary")).toString()
                  == QStringLiteral("Real summary"),
              "empty first description does not block real one");
    }

    b.openFeed(base + QStringLiteral("/content/feed.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000),
          "batch868 content fetch finishes");
    check(b.episodes().size() == 5, "batch868 content five episodes");
    if (b.episodes().size() == 5) {
        auto summary = [&](int i) {
            return b.episodes().at(i).toMap()
                .value(QStringLiteral("summary")).toString();
        };
        check(summary(0) == QStringLiteral("Full notes here"),
              "batch868 empty description falls back to content:encoded");
        check(summary(1) == QStringLiteral("Short desc"),
              "batch868 description wins over earlier content:encoded");
        check(summary(2) == QStringLiteral("A short subtitle"),
              "batch868 itunes subtitle is summary fallback");
        check(summary(3) == QStringLiteral("Desc wins"),
              "batch868 description wins over earlier subtitle");
        check(!b.episodes().at(4).toMap()
                   .contains(QStringLiteral("summary")),
              "batch868 all-empty notes carry no summary key");
    }

    // Security batch821: feed fields are server-controlled. Titles
    // were stored/displayed verbatim (bidi spoof, unbounded: a
    // >1 MiB channel title saved to subscriptions.json makes the
    // batch381 bounded load drop every subscription next launch),
    // episode link/audio kept userinfo (https://trusted@evil/
    // host disguise + credentials handed to the handler) at any
    // length (argv to xdg-open), and dates were unbounded.
    const QString filler(5000, QLatin1Char('x'));
    const QByteArray hostile = QStringLiteral(
        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel>"
        "<title>Safe\u202e%3</title>"
        "<item><title>Ep\u202e%1</title>"
        "<link>https://www.example.com@evil.example/ep?x=1</link>"
        "<enclosure url=\"https://user:pass@cdn.example/a.mp3\"/>"
        "<pubDate>%1</pubDate></item>"
        "<item><title>Huge Link</title>"
        "<link>https://example.com/%2</link></item>"
        "</channel></rss>")
        .arg(filler, QString(9000, QLatin1Char('y')),
             QString(1200000, QLatin1Char('z'))).toUtf8();
    QObject::disconnect(&server, nullptr, nullptr, nullptr);
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = server.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, [s, hostile] {
            if (!s->readAll().contains("\r\n\r\n")) return;
            s->write("HTTP/1.1 200 OK\r\nContent-Type: "
                     "application/rss+xml\r\nContent-Length: "
                     + QByteArray::number(hostile.size())
                     + "\r\nConnection: close\r\n\r\n" + hostile);
            s->disconnectFromHost();
        });
    });
    b.subscribe(base + QStringLiteral("/hostile.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000),
          "hostile fetch finishes");
    check(b.feedTitle().size() <= 512
              && !b.feedTitle().contains(QChar(0x202e)),
          "feed title capped, bidi stripped");
    check(b.episodes().size() == 2, "hostile two episodes");
    if (b.episodes().size() == 2) {
        const QVariantMap e1 = b.episodes().at(0).toMap();
        const QVariantMap e2 = b.episodes().at(1).toMap();
        const QString t = e1.value(QStringLiteral("title")).toString();
        check(t.size() <= 512 && !t.contains(QChar(0x202e)),
              "episode title capped, bidi stripped");
        check(e1.value(QStringLiteral("link")).toString()
                  == QStringLiteral("https://evil.example/ep?x=1"),
              "episode link userinfo stripped, real host kept");
        check(e1.value(QStringLiteral("audio")).toString()
                  == QStringLiteral("https://cdn.example/a.mp3"),
              "enclosure credentials stripped");
        check(e1.value(QStringLiteral("date")).toString().size() <= 128,
              "episode date capped");
        check(!e2.contains(QStringLiteral("link")),
              "oversize episode link dropped, no dead button");
    }
    check(b.subscriptions().size() == 1
              && b.subscriptions().at(0).toMap()
                     .value(QStringLiteral("title")).toString().size()
                     <= 512,
          "stored subscription title capped");
    {
        PodcastsBackend reopened;
        check(reopened.subscriptions().size() == 1,
              "subscriptions survive reopen after hostile title");
    }

    b.openFeed(base + QStringLiteral("/typed/feed.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000),
          "typed rss fetch finishes");
    check(b.episodes().size() == 8, "typed rss eight episodes");
    if (b.episodes().size() == 8) {
        auto audioAt = [&](int at) {
            return b.episodes().at(at).toMap()
                .value(QStringLiteral("audio")).toString();
        };
        const QString dir = base + QStringLiteral("/typed/");
        check(audioAt(0) == dir + QStringLiteral("a1.mp3"),
              "rss cover enclosure after audio does not replace it");
        check(audioAt(1) == dir + QStringLiteral("a2.mp3"),
              "rss audio enclosure after cover wins");
        check(!b.episodes().at(2).toMap()
                   .contains(QStringLiteral("audio")),
              "rss cover-only episode has no audio button");
        check(audioAt(3) == dir + QStringLiteral("a4.mp3"),
              "rss typed audio beats earlier untyped enclosure");
        check(audioAt(4) == dir + QStringLiteral("a5.mp3"),
              "rss typed audio (case/params) beats later untyped");
        check(audioAt(5) == dir + QStringLiteral("a6.mp3"),
              "rss first of two audio enclosures wins");
        check(audioAt(6) == dir + QStringLiteral("v7.mp4"),
              "rss video-only enclosure still opens as episode media");
        check(audioAt(7) == dir + QStringLiteral("a8.mp3"),
              "rss audio beats earlier video enclosure");
    }

    b.openFeed(base + QStringLiteral("/typedatom/feed.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000),
          "typed atom fetch finishes");
    check(b.episodes().size() == 1, "typed atom one episode");
    if (b.episodes().size() == 1)
        check(b.episodes().at(0).toMap()
                  .value(QStringLiteral("audio")).toString()
                  == base + QStringLiteral("/typedatom/ep.mp3"),
              "atom audio enclosure link beats earlier cover link");

    b.openFeed(base + QStringLiteral("/dc/feed.xml"));
    check(waitUntil([&] { return !b.busy(); }, 10000), "dc fetch finishes");
    check(b.episodes().size() == 6, "dc six episodes");
    if (b.episodes().size() == 6) {
        const auto dateAt = [&b](int i) {
            return b.episodes().at(i).toMap()
                .value(QStringLiteral("date")).toString();
        };
        check(dateAt(0) == QStringLiteral("2026-01-04T00:00:00Z"),
              "batch1103 dc:date-only episode keeps its date");
        check(dateAt(1).startsWith(QStringLiteral("Fri, 02 Jan 2026")),
              "batch1103 pubDate wins over earlier dc:date");
        check(dateAt(2) == QStringLiteral("2026-01-04T00:00:00Z"),
              "batch1103 dc:date wins over updated");
        check(dateAt(3) == QStringLiteral("2026-01-06T00:00:00Z"),
              "batch1103 dcterms:date-only episode keeps its date");
        check(dateAt(4) == QStringLiteral("2026-01-07T00:00:00Z"),
              "batch1103 empty dc:date does not block a real one");
        check(dateAt(5).isEmpty(),
              "batch1103 foreign/plain date is not a stated date");
    }

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
