// Harness for src/depth4.h: paragraph join/sort/move/jump,
// quote/checklist/list-marker lines, trim-lines, dedupe
// keep-last, key=value sort, repeated-word collapse,
// punctuation normalise/smarten, PascalCase/CONSTANT_CASE,
// reverse words, URL query parse/build, JSON flatten,
// NDJSON <-> array, word-frequency report, text insights.
// Invalid input must fail with a reason and change nothing;
// unchanged input records no edit (changed=false).
#include "depth4.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using namespace textdepth4;

static QString applied(const QString& text, const EditResult& r) {
    return text.left(r.rangeStart) + r.replacement
        + text.mid(r.rangeEnd);
}
static EditResult op(const QString& text, const QString& name,
                     int s = 0, int e = 0) {
    return applyDepth4(text, s, e, name, 0, QString());
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QString t;
    EditResult r;

    // Join paragraphs: lines join, blank lines kept, trailing
    // newline kept, selection scope respected.
    t = QStringLiteral("one\ntwo\n\nthree\nfour\n");
    check(applied(t, op(t, QStringLiteral("join-paragraphs")))
              == QStringLiteral("one two\n\nthree four\n"),
          "join paragraphs");
    check(!op(t, QStringLiteral("join-paragraphs")).changed == false,
          "join paragraphs changed");
    t = QStringLiteral("already one\n\npara two");
    r = op(t, QStringLiteral("join-paragraphs"));
    check(r.ok && !r.changed, "join paragraphs unchanged no phantom");
    check(!op(QStringLiteral("  \n\n "),
              QStringLiteral("join-paragraphs")).ok,
          "join paragraphs empty refused");

    // Sort paragraphs both ways, stable, case-folded.
    t = QStringLiteral("banana\n\nApple\n\ncherry");
    check(applied(t, op(t, QStringLiteral("sort-paragraphs")))
              == QStringLiteral("Apple\n\nbanana\n\ncherry"),
          "sort paragraphs asc");
    check(applied(t, op(t, QStringLiteral("sort-paragraphs-desc")))
              == QStringLiteral("cherry\n\nbanana\n\nApple"),
          "sort paragraphs desc");
    t = QStringLiteral("Same\nx\n\na\n\nsame\nx");
    check(applied(t, op(t, QStringLiteral("sort-paragraphs-desc")))
              == QStringLiteral("Same\nx\n\nsame\nx\n\na"),
          "sort paragraphs desc stable for equal keys");

    // Move paragraph up/down; edges are unchanged, not errors.
    t = QStringLiteral("first\n\nsecond\nlines\n\nthird\n");
    r = op(t, QStringLiteral("move-paragraph-down"), 2, 2);
    check(applied(t, r)
              == QStringLiteral("second\nlines\n\nfirst\n\nthird\n"),
          "move paragraph down");
    check(applied(t, r).mid(r.selectionStart,
                                   r.selectionEnd - r.selectionStart)
                     == QStringLiteral("first"),
          "move paragraph selects moved block");
    r = op(t, QStringLiteral("move-paragraph-up"), 0, 0);
    check(r.ok && !r.changed, "move first paragraph up unchanged");
    r = op(t, QStringLiteral("move-paragraph-down"),
           int(t.size()) - 2, int(t.size()) - 2);
    check(r.ok && !r.changed, "move last paragraph down unchanged");
    t = QStringLiteral("only\npara");
    r = op(t, QStringLiteral("move-paragraph-down"), 1, 1);
    check(r.ok && !r.changed, "move single paragraph unchanged");
    check(!op(QStringLiteral(""), QStringLiteral("move-paragraph-up"))
               .ok,
          "move paragraph empty refused");

    // Paragraph jump offsets.
    t = QStringLiteral("one\nstill one\n\ntwo\n\nthree");
    check(paragraphJumpOffset(t, 0, true) == 15, "jump next paragraph");
    check(paragraphJumpOffset(t, 5, true) == 15,
          "jump next from mid-paragraph");
    check(paragraphJumpOffset(t, 16, false) == 15,
          "jump back lands on paragraph start");
    check(paragraphJumpOffset(t, 15, false) == 0,
          "jump back to previous paragraph");
    check(paragraphJumpOffset(t, int(t.size()), true) == -1,
          "jump next at end none");
    check(paragraphJumpOffset(t, 0, false) == -1,
          "jump back at start none");

    // Quote lines toggle.
    t = QStringLiteral("alpha\n\n  beta");
    r = op(t, QStringLiteral("quote-lines"));
    check(applied(t, r)
              == QStringLiteral("\"alpha\"\n\n  \"beta\""),
          "quote lines");
    check(applied(applied(t, r),
                  op(applied(t, r), QStringLiteral("quote-lines")))
              == t,
          "quote lines toggle off");
    t = QStringLiteral("\n\n");
    r = op(t, QStringLiteral("quote-lines"));
    check(r.ok && !r.changed, "quote blank lines unchanged");

    // Checklist lines, idempotent.
    t = QStringLiteral("milk\n- [x] eggs\n  bread");
    r = op(t, QStringLiteral("checklist-lines"));
    check(applied(t, r)
              == QStringLiteral(
                     "- [ ] milk\n- [x] eggs\n  - [ ] bread"),
          "checklist lines");
    r = op(applied(t, r), QStringLiteral("checklist-lines"));
    check(r.ok && !r.changed, "checklist rerun unchanged");

    // Strip list markers (bullets, checkboxes, numbering).
    t = QStringLiteral(
        "- alpha\n* [ ] beta\n1. gamma\n2) delta\nplain");
    check(applied(t, op(t, QStringLiteral("strip-list-markers")))
              == QStringLiteral("alpha\nbeta\ngamma\ndelta\nplain"),
          "strip list markers");

    // Trim lines both ends.
    t = QStringLiteral("  alpha  \n\tbeta\t\n   ");
    check(applied(t, op(t, QStringLiteral("trim-lines")))
              == QStringLiteral("alpha\nbeta\n"),
          "trim lines");

    // Dedupe keeping last; blank lines survive.
    t = QStringLiteral("a\n\nb\na\n\nc\nb");
    check(applied(t, op(t, QStringLiteral("dedupe-keep-last")))
              == QStringLiteral("\na\n\nc\nb"),
          "dedupe keep last");

    // Sort key=value blocks; comments/blank break blocks.
    t = QStringLiteral(
        "# config\nZEBRA=1\napple=2\n\nbeta: 3\nalpha: 4\nnote");
    check(applied(t, op(t, QStringLiteral("sort-key-value")))
              == QStringLiteral("# config\napple=2\nZEBRA=1\n\n"
                                 "alpha: 4\nbeta: 3\nnote"),
          "sort key value blocks");
    t = QStringLiteral("a=1\nb=2");
    r = op(t, QStringLiteral("sort-key-value"));
    check(r.ok && !r.changed, "sort key value already sorted");

    // Collapse repeated words.
    t = QStringLiteral("The the cat sat sat. A a dog, dog ran.");
    check(applied(t, op(t, QStringLiteral("collapse-repeated-words")))
              == QStringLiteral("The cat sat. A dog, dog ran."),
          "collapse repeated words");
    t = QStringLiteral("ha ha ha");
    check(applied(t, op(t, QStringLiteral("collapse-repeated-words")))
              == QStringLiteral("ha"),
          "collapse triple repeat");
    check(!op(QStringLiteral(" "),
              QStringLiteral("collapse-repeated-words")).ok,
          "collapse repeated empty refused");
    // batch658: a blank line is a paragraph boundary, not the
    // space between a doubled word. The old \s+ separator ate
    // the boundary (and the next paragraph's first word) when
    // a paragraph happened to end with the word the next one
    // starts with -- a heading over its own body included.
    t = QStringLiteral("Notes\n\nNotes are below.");
    r = op(t, QStringLiteral("collapse-repeated-words"));
    check(r.ok && !r.changed && applied(t, r) == t,
          "collapse keeps paragraph boundary");
    t = QStringLiteral("ends with the\n  \nThe next part");
    r = op(t, QStringLiteral("collapse-repeated-words"));
    check(r.ok && !r.changed && applied(t, r) == t,
          "collapse keeps spaced blank line");
    t = QStringLiteral("ends with the\r\n\r\nThe next part");
    r = op(t, QStringLiteral("collapse-repeated-words"));
    check(r.ok && !r.changed && applied(t, r) == t,
          "collapse keeps CRLF paragraph boundary");
    // A repeat inside a paragraph still collapses, including
    // across one wrapped line, and a real double before a
    // boundary collapses without touching the boundary.
    t = QStringLiteral("the\nthe cat\n\ncat nap");
    check(applied(t, op(t, QStringLiteral("collapse-repeated-words")))
              == QStringLiteral("the cat\n\ncat nap"),
          "collapse wrapped line, boundary kept");
    t = QStringLiteral("the the end\n\nEnd of it");
    check(applied(t, op(t, QStringLiteral("collapse-repeated-words")))
              == QStringLiteral("the end\n\nEnd of it"),
          "collapse double before boundary only");

    // Normalise punctuation.
    t = QString::fromUtf8("“Hi,” she said — it’s fine… 3–4");
    check(applied(t, op(t, QStringLiteral("normalize-punctuation")))
              == QStringLiteral("\"Hi,\" she said -- it's fine... 3-4"),
          "normalize punctuation");

    // Smarten quotes.
    t = QStringLiteral("\"Hi,\" she said. It's fine... wait--go");
    check(applied(t, op(t, QStringLiteral("smarten-quotes")))
              == QString::fromUtf8(
                     "“Hi,” she said. It’s fine… wait—go"),
          "smarten quotes");

    // Identifier styles.
    t = QStringLiteral("my http_server-name");
    check(applied(t, op(t, QStringLiteral("identifier-pascal"), 3, 3))
              == QStringLiteral("my HttpServerName"),
          "identifier pascal word at cursor");
    check(applied(t, op(t, QStringLiteral("identifier-constant"), 3, 3))
              == QStringLiteral("my HTTP_SERVER_NAME"),
          "identifier constant word at cursor");
    check(!op(QStringLiteral("  "), QStringLiteral("identifier-pascal"),
              1, 1).ok,
          "identifier pascal no word refused");

    // Reverse words.
    t = QStringLiteral("one two three");
    check(applied(t, op(t, QStringLiteral("reverse-words")))
              == QStringLiteral("three two one"),
          "reverse words");
    check(!op(QStringLiteral("solo"), QStringLiteral("reverse-words"))
               .ok,
          "reverse one word refused");

    // URL query parse/build round trip.
    t = QStringLiteral(
        "https://example.com/s?q=hello+world&page=2&q=again#frag");
    r = op(t, QStringLiteral("url-query-parse"));
    check(applied(t, r)
              == QStringLiteral("q = hello world\npage = 2\nq = again"),
          "url query parse");
    check(applied(applied(t, r),
                  op(applied(t, r), QStringLiteral("url-query-build")))
              == QStringLiteral("q=hello%20world&page=2&q=again"),
          "url query build round trip");
    check(!op(QStringLiteral("https://example.com/no-query"),
              QStringLiteral("url-query-parse")).ok,
          "url query parse no params refused");
    r = op(QStringLiteral("a = 1\njust words"),
           QStringLiteral("url-query-build"));
    check(!r.ok && r.error.contains(QStringLiteral("line 2")),
          "url query build bad line named");
    // Backend batch1048: a decoded newline/CR, an '=' inside a
    // key, edge spaces, or a value that itself looks quoted
    // cannot survive the plain "key = value" line shape: parse
    // used to emit extra lines / a split key, and build then
    // invented or corrupted parameters. Such keys/values are
    // JSON-quoted on parse and unquoted on build, so the pair
    // round-trips exactly; plain values stay plain.
    t = QStringLiteral("a=hello%0Ab%3Devil&c=2");
    r = op(t, QStringLiteral("url-query-parse"));
    check(applied(t, r)
              == QStringLiteral("a = \"hello\\nb=evil\"\nc = 2"),
          "url query parse newline value quoted one line");
    check(applied(applied(t, r),
                  op(applied(t, r), QStringLiteral("url-query-build")))
              == t,
          "url query newline value round trip");
    t = QStringLiteral("a%3Db=v");
    r = op(t, QStringLiteral("url-query-parse"));
    check(applied(t, r) == QStringLiteral("\"a=b\" = v"),
          "url query parse equals key quoted");
    check(applied(applied(t, r),
                  op(applied(t, r), QStringLiteral("url-query-build")))
              == t,
          "url query equals key round trip");
    t = QStringLiteral("a=%20x%20&b=%22hi%22&c=x%0Dy");
    r = op(t, QStringLiteral("url-query-parse"));
    check(applied(t, r)
              == QStringLiteral("a = \" x \"\nb = \"\\\"hi\\\"\"\n"
                                "c = \"x\\ry\""),
          "url query parse edge-space/quoted/CR values quoted");
    check(applied(applied(t, r),
                  op(applied(t, r), QStringLiteral("url-query-build")))
              == t,
          "url query edge-space/quoted/CR round trip");
    t = QStringLiteral("a%0Ab=v");
    r = op(t, QStringLiteral("url-query-parse"));
    check(applied(applied(t, r),
                  op(applied(t, r), QStringLiteral("url-query-build")))
              == t,
          "url query newline key round trip");

    // Flatten JSON.
    t = QStringLiteral(
        "{\"user\":{\"name\":\"Ada\",\"tags\":[\"x\",\"y\"]},"
        "\"n\":3,\"ok\":true,\"empty\":{}}");
    check(applied(t, op(t, QStringLiteral("flatten-json")))
              == QStringLiteral("empty = {}\nn = 3\nok = true\n"
                                 "user.name = Ada\n"
                                 "user.tags[0] = x\n"
                                 "user.tags[1] = y"),
          "flatten json");
    check(!op(QStringLiteral("{bad"), QStringLiteral("flatten-json"))
               .ok,
          "flatten invalid json refused");
    check(!op(QStringLiteral("{}"), QStringLiteral("flatten-json")).ok,
          "flatten empty json refused");

    // NDJSON <-> array.
    t = QStringLiteral("{\"a\":1}\n{\"a\":2}\n123\n\"x\"");
    r = op(t, QStringLiteral("ndjson-to-array"));
    check(r.ok && applied(t, r).startsWith(QLatin1Char('['))
              && applied(t, r).contains(QStringLiteral("\"a\": 2")),
          "ndjson to array");
    check(applied(applied(t, r),
                  op(applied(t, r), QStringLiteral("array-to-ndjson")))
              == QStringLiteral("{\"a\":1}\n{\"a\":2}\n123\n\"x\""),
          "array to ndjson round trip");
    r = op(QStringLiteral("{\"a\":1}\nnot json"),
           QStringLiteral("ndjson-to-array"));
    check(!r.ok && r.error.contains(QStringLiteral("line 2")),
          "ndjson bad line named");
    check(!op(QStringLiteral("{\"a\":1}"),
              QStringLiteral("array-to-ndjson")).ok,
          "array to ndjson non-array refused");
    check(!op(QStringLiteral("[]"), QStringLiteral("array-to-ndjson"))
               .ok,
          "array to ndjson empty refused");

    // Word-frequency report + insights.
    t = QStringLiteral("Cat dog cat. Dog bird cat!");
    check(wordFrequencyReport(t, 2)
              == QStringLiteral("cat\t3\ndog\t2"),
          "word frequency report");
    check(wordFrequencyReport(QStringLiteral("123 456"), 5).isEmpty(),
          "word frequency report empty");
    const Insights ins =
        textInsights(QStringLiteral("one two two threeee"));
    check(ins.totalWords == 4 && ins.uniqueWords == 3,
          "insights word counts");
    check(std::abs(ins.averageWordLength - 4.0) < 0.001,
          "insights average length");
    check(ins.longestWord == QStringLiteral("threeee"),
          "insights longest word");
    check(textInsights(QString()).totalWords == 0,
          "insights empty");

    // Unknown op refused.
    check(!op(t, QStringLiteral("nope")).ok, "unknown op refused");

    std::printf("depth4: %d/%d checks passed\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
