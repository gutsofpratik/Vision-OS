// Harness for src/depth.h: JSON/XML format+validate, Base64/URL
// codecs, number increment/decrement, paragraph reflow, sort
// variants, reverse selection, bookmarks, symbol outline, line
// diff, hashing, session snapshots, spell word extraction and
// word frequency. Invalid input must fail with a reason and
// change nothing; identical output reports changed=false.
#include "depth.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using namespace textdepth;

static QString applied(const QString& text, const EditResult& r) {
    return text.left(r.rangeStart) + r.replacement
        + text.mid(r.rangeEnd);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // JSON format / minify / validate.
    auto r = formatJson(QStringLiteral("{\"b\":1,\"a\":[2,3]}"), 0, 0, false);
    check(r.ok && r.changed
              && applied(QStringLiteral("{\"b\":1,\"a\":[2,3]}"), r)
                     .contains(QStringLiteral("\n")),
          "json format indents");
    r = formatJson(QStringLiteral("{ \"a\" : 1 }"), 0, 0, true);
    check(r.ok && r.replacement == QStringLiteral("{\"a\":1}"),
          "json minify");
    r = formatJson(QStringLiteral("{\"a\": }"), 0, 0, false);
    check(!r.ok && !r.error.isEmpty() && !r.changed,
          "json invalid: error, no change");
    r = formatJson(QStringLiteral("x = {\"a\":1} y"), 4, 11, true);
    check(r.ok && applied(QStringLiteral("x = {\"a\":1} y"), r)
                       == QStringLiteral("x = {\"a\":1} y"),
          "json selection scope, already minified");
    check(!r.changed, "json identical: changed=false");

    // XML format / validate.
    const QString xml = QStringLiteral(
        "<root><item id=\"1\">hi</item><empty/></root>");
    r = formatXml(xml, 0, 0);
    check(r.ok && r.replacement.contains(QStringLiteral("\n  <item")),
          "xml format indents children");
    check(formatXml(r.replacement, 0, 0).replacement == r.replacement,
          "xml format idempotent");
    r = formatXml(QStringLiteral("<root><open></root>"), 0, 0);
    check(!r.ok && r.error.contains(QStringLiteral("line")),
          "xml invalid: error with position");
    r = formatXml(QStringLiteral("plain text"), 0, 0);
    check(!r.ok, "xml no element refused");

    // Codecs.
    r = codec(QStringLiteral("héllo"), 0, 0,
              QStringLiteral("base64-encode"));
    check(r.ok && codec(r.replacement, 0, 0,
                        QStringLiteral("base64-decode")).replacement
                      == QStringLiteral("héllo"),
          "base64 round trip (utf8)");
    check(!codec(QStringLiteral("!!!not base64!!!"), 0, 0,
                 QStringLiteral("base64-decode")).ok,
          "base64 invalid refused");
    check(!codec(QStringLiteral("/w=="), 0, 0,
                 QStringLiteral("base64-decode")).ok,
          "base64 non-text refused");
    r = codec(QStringLiteral("a b&c/d?e"), 0, 0,
              QStringLiteral("url-encode"));
    check(r.replacement == QStringLiteral("a%20b%26c%2Fd%3Fe"),
          "url encode");
    check(codec(r.replacement, 0, 0,
                QStringLiteral("url-decode")).replacement
              == QStringLiteral("a b&c/d?e"),
          "url decode round trip");
    check(!codec(QStringLiteral("100%zz"), 0, 0,
                 QStringLiteral("url-decode")).ok,
          "url bad escape refused");

    // Number bump: cursor, padding, float, hex, sign rules.
    const QString nums = QStringLiteral("item 007 of 1.50, 0x1f, utf-8, -3");
    r = bumpNumber(nums, 8, 8, 1); // inside 007
    check(r.ok && applied(nums, r)
                       == QStringLiteral("item 008 of 1.50, 0x1f, utf-8, -3"),
          "increment keeps zero padding");
    r = bumpNumber(nums, 15, 15, 1); // 1.50
    check(applied(nums, r).contains(QStringLiteral("2.50")),
          "increment float keeps decimals");
    r = bumpNumber(nums, 22, 22, 1); // 0x1f
    check(applied(nums, r).contains(QStringLiteral("0x20")),
          "increment hex");
    r = bumpNumber(nums, 28, 28, 1); // the 8 in utf-8
    check(applied(nums, r).contains(QStringLiteral("utf-9")),
          "hyphen is not a sign");
    r = bumpNumber(nums, int(nums.size()) - 1, int(nums.size()) - 1, -1);
    check(applied(nums, r).endsWith(QStringLiteral("-4")),
          "decrement negative");
    check(!bumpNumber(QStringLiteral("no digits"), 2, 2, 1).ok,
          "no number at cursor: error");
    r = bumpNumber(QStringLiteral("42"), 0, 2, 10);
    check(r.replacement == QStringLiteral("52"),
          "increment selection by step");

    // Reflow wrap / unwrap.
    const QString para = QStringLiteral(
        "one two three four five six seven eight nine ten\n\n"
        "- a list item that is quite long indeed yes\n"
        "  continuation of the item here");
    r = reflowParagraph(para, 0, int(para.size()), 20, false);
    bool within = true;
    for (const QString& line : r.replacement.split(QLatin1Char('\n')))
        if (line.size() > 20
            && line.trimmed().contains(QLatin1Char(' ')))
            within = false;
    check(r.ok && within && r.changed, "wrap paragraph to width");
    check(r.replacement.contains(QStringLiteral("\n\n- a list")),
          "wrap keeps blank line + list item");
    const QString twoParas =
        QStringLiteral("line one\nline two\n\nnext para");
    r = reflowParagraph(twoParas, 0, int(twoParas.size()), 72, true);
    check(r.replacement
              == QStringLiteral("line one line two\n\nnext para"),
          "unwrap joins paragraph lines only");
    check(!reflowParagraph(QStringLiteral("short"), 0, 0, 72, false)
               .changed,
          "wrap already-fitting: changed=false");

    // Sort variants.
    const QString list = QStringLiteral("banana\nApple\nbanana\nfig\n");
    r = sortVariant(list, 0, 0, QStringLiteral("sort-unique"));
    check(applied(list, r)
              == QStringLiteral("Apple\nbanana\nfig\n")
              && r.affected == 1,
          "sort unique dedupes case-folded, keeps final newline");
    r = sortVariant(QStringLiteral("ccc\na\nbb"), 0, 0,
                    QStringLiteral("sort-length"));
    check(r.replacement == QStringLiteral("a\nbb\nccc"),
          "sort by length");

    // Reverse selection incl. astral code point.
    const QString rev = QStringLiteral("ab\U0001F600c");
    r = reverseSelection(rev, 0, int(rev.size()));
    check(r.replacement == QStringLiteral("c\U0001F600ba"),
          "reverse selection by code point");

    // Bookmarks.
    QList<int> marks;
    marks = toggleBookmark(marks, 5);
    marks = toggleBookmark(marks, 2);
    check(marks == QList<int>({2, 5}), "bookmark toggle sorts");
    check(nextBookmark(marks, 2, false) == 5
              && nextBookmark(marks, 5, false) == 2
              && nextBookmark(marks, 2, true) == 5,
          "bookmark next/prev wrap");
    marks = toggleBookmark(marks, 2);
    check(marks == QList<int>({5}), "bookmark toggle off");
    check(nextBookmark({}, 1, false) == -1, "no bookmarks: -1");
    check(pruneBookmarks({1, 3, 99, 3}, 10) == QList<int>({1, 3}),
          "bookmark prune clamps + dedupes");

    // Outline: headings (fence-aware), python, js, cpp.
    const QString doc = QStringLiteral(
        "# Title\n\n```\n# not a heading\n```\n\n## Section\n\n"
        "def compute(x):\n    pass\n\n"
        "const run = (a) => a;\n"
        "class Widget {\n};\n"
        "int main() {\n  if (x) {\n  }\n}\n");
    const auto items = outline(doc);
    QStringList titles;
    for (const auto& item : items) titles.append(item.title);
    check(titles.contains(QStringLiteral("Title"))
              && titles.contains(QStringLiteral("Section"))
              && !titles.contains(QStringLiteral("not a heading")),
          "outline headings skip fenced code");
    check(titles.contains(QStringLiteral("compute()"))
              && titles.contains(QStringLiteral("run()"))
              && titles.contains(QStringLiteral("Widget"))
              && titles.contains(QStringLiteral("main()"))
              && !titles.contains(QStringLiteral("if()")),
          "outline code symbols, no control keywords");
    check(items.first().line == 1 && items.first().pos == 0,
          "outline line/pos");

    // Diff.
    auto d = diffLines(QStringLiteral("a\nb\nc\n"),
                       QStringLiteral("a\nB\nc\nd\n"));
    check(!d.identical && d.added == 2 && d.removed == 1
              && d.text.contains(QStringLiteral("-b"))
              && d.text.contains(QStringLiteral("+B"))
              && d.text.contains(QStringLiteral("@@")),
          "diff counts + unified hunks");
    d = diffLines(QStringLiteral("same\n"), QStringLiteral("same\n"));
    check(d.identical && d.added == 0 && d.removed == 0,
          "diff identical");
    d = diffLines(QString(), QStringLiteral("new\n"));
    check(d.added == 1 && d.removed == 0, "diff from empty");

    // Hash (known vector for "abc").
    check(hashHex(QStringLiteral("abc"), QStringLiteral("sha256"))
              == QStringLiteral(
                     "ba7816bf8f01cfea414140de5dae2223b00361a396177a"
                     "9cb410ff61f20015ad"),
          "sha256 known vector");
    check(hashHex(QStringLiteral("abc"), QStringLiteral("md5"))
              == QStringLiteral("900150983cd24fb0d6963f7d28e17f72"),
          "md5 known vector");

    // Session snapshot.
    const QList<SessionEntry> session = {
        {QStringLiteral("/a.txt"), 12, false},
        {QStringLiteral("/b.txt"), 0, true},
        {QStringLiteral("/a.txt"), 99, true},  // dup path dropped
        {QStringLiteral("  "), 0, false},      // no path dropped
    };
    const auto restored = decodeSession(encodeSession(session));
    check(restored.size() == 2 && restored.at(0).cursor == 12
              && restored.at(1).current,
          "session round trip, dup/blank dropped");
    check(decodeSession(QByteArray("junk")).isEmpty(),
          "session corrupt restores nothing");

    // Spell word extraction + frequency.
    const auto words = extractWords(QStringLiteral(
        "Hello hello world, don't split utf8 or x_1 or v2 items"));
    QStringList surfaces;
    for (const auto& w : words) surfaces.append(w.word);
    check(surfaces.contains(QStringLiteral("Hello"))
              && surfaces.contains(QStringLiteral("don't"))
              && !surfaces.contains(QStringLiteral("utf8")),
          "extract words skips digit-glued tokens");
    check(words.first().count == 2, "extract words counts repeats");
    const auto freq = wordFrequency(
        QStringLiteral("the cat the dog the bird"), 2);
    check(freq.size() == 2 && freq.first().word == QStringLiteral("the")
              && freq.first().count == 3,
          "word frequency top-N");

    std::printf("depth-test: %d/%d PASS\n", checks - failures, checks);
    return failures ? 1 : 0;
}
