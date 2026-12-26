// Harness for backend batch924: stripHtml removed every tag
// with no separator, so block markup in an episode description
// glued words together ("<p>First para.</p><p>Second</p>" read
// "First para.Second", "line<br>next" read "linenext", list
// items ran into each other). Block-level tags are word
// boundaries; inline tags (<b>, <i>, <a>) are not, so
// "wor<b>d</b>" and "<i>hello</i>." must stay glued. Harness,
// NOT VM proof.
#include "feedparse.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
static void check(const QString& got, const QString& want,
                  const char* label) {
    ++checks;
    const bool ok = got == want;
    std::printf("%s %s (got \"%s\")\n", ok ? "PASS" : "FAIL", label,
                qPrintable(got));
    if (!ok) ++failures;
}
static QString summaryOf(const QString& html) {
    const QByteArray rss =
        ("<?xml version=\"1.0\"?><rss version=\"2.0\"><channel>"
         "<title>Show</title><item><title>Ep</title>"
         "<description><![CDATA[" + html + "]]></description>"
         "</item></channel></rss>").toUtf8();
    const FeedParse::Result r =
        FeedParse::parse(rss, QUrl(QStringLiteral("https://example.com/feed")));
    if (r.episodes.isEmpty()) return QStringLiteral("<no episode>");
    return r.episodes.first().toMap()
        .value(QStringLiteral("summary")).toString();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    check(summaryOf(QStringLiteral("<p>First para.</p><p>Second para</p>")),
          QStringLiteral("First para. Second para"),
          "paragraphs separated");
    check(summaryOf(QStringLiteral("line<br>next<br/>third")),
          QStringLiteral("line next third"), "br is a word boundary");
    check(summaryOf(QStringLiteral("<ul><li>one</li><li>two</li></ul>")),
          QStringLiteral("one two"), "list items separated");
    check(summaryOf(QStringLiteral("<div>alpha</div><div>beta</div>")),
          QStringLiteral("alpha beta"), "divs separated");
    check(summaryOf(QStringLiteral("<h2>Heading</h2>body text")),
          QStringLiteral("Heading body text"), "heading separated");
    check(summaryOf(QStringLiteral("wor<b>d</b> and <i>hello</i>.")),
          QStringLiteral("word and hello."),
          "inline tags stay glued");
    check(summaryOf(QStringLiteral(
              "see <a href=\"https://example.com\">the site</a> now")),
          QStringLiteral("see the site now"), "link text inline");
    check(summaryOf(QStringLiteral("<P CLASS=\"x\">Caps</P><P>Next</P>")),
          QStringLiteral("Caps Next"), "uppercase block tags");
    check(summaryOf(QStringLiteral("plain summary")),
          QStringLiteral("plain summary"), "plain text unchanged");
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
