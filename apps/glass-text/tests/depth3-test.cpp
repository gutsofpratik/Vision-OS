// Harness for src/depth3.h: invert/smart-title case, capitalise
// lines, numeric sort, paragraph dedupe/numbering, line affixes,
// strip-leading, trim blank edges, sentence split, accent fold,
// wrap column, occurrence count, number/date extraction,
// character codes, go-to-percent, lorem paragraphs, password
// generation, checksum validation. Invalid input must fail with
// a reason and change nothing; unchanged input records no edit.
#include "depth3.h"
#include <QCoreApplication>
#include <cstdio>
#include <random>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using namespace textdepth3;

static QString applied(const QString& text, const EditResult& r) {
    return text.left(r.rangeStart) + r.replacement
        + text.mid(r.rangeEnd);
}
static EditResult op(const QString& text, const QString& name,
                     int s = 0, int e = 0, int arg = 0,
                     const QString& argText = QString()) {
    return applyDepth3(text, s, e, name, arg, argText);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Invert case: selection, word at cursor, refusal.
    QString t = QStringLiteral("Hello World");
    check(applied(t, op(t, QStringLiteral("invert-case"), 0, 5))
              == QStringLiteral("hELLO World"), "invert selection");
    check(applied(t, op(t, QStringLiteral("invert-case"), 7, 7))
              == QStringLiteral("Hello wORLD"), "invert word at cursor");
    check(!op(QStringLiteral("  "), QStringLiteral("invert-case"), 1, 1).ok,
          "invert no word refused");

    // Smart title: minor words, first/last, colon, acronym, mixed.
    check(smartTitle(QStringLiteral("the lord of the rings"))
              == QStringLiteral("The Lord of the Rings"),
          "smart title minor words");
    check(smartTitle(QStringLiteral("a tale of two cities: the sequel"))
              == QStringLiteral("A Tale of Two Cities: The Sequel"),
          "smart title colon");
    check(smartTitle(QStringLiteral("NASA and the McDonald files"))
              == QStringLiteral("NASA and the McDonald Files"),
          "smart title keeps acronym/mixed");
    check(smartTitle(QStringLiteral("what to look for"))
              == QStringLiteral("What to Look For"),
          "smart title last word capitalised");
    check(!op(QStringLiteral(" \n"), QStringLiteral("smart-title")).ok,
          "smart title blank refused");

    // Capitalise lines.
    t = QStringLiteral("  hello\nworld\n123 go\nAlready");
    check(applied(t, op(t, QStringLiteral("capitalise-lines")))
              == QStringLiteral("  Hello\nWorld\n123 Go\nAlready"),
          "capitalise lines");

    // Numeric sort asc/desc, stable, unnumbered last.
    t = QStringLiteral("item 10\nplain\nitem 2\nitem -3\nitem 2b");
    // "2b": number regex finds 2; stable after "item 2".
    check(applied(t, op(t, QStringLiteral("sort-numeric")))
              == QStringLiteral("item -3\nitem 2\nitem 2b\nitem 10\nplain"),
          "sort numeric asc");
    check(applied(t, op(t, QStringLiteral("sort-numeric-desc")))
              == QStringLiteral("item 10\nitem 2\nitem 2b\nitem -3\nplain"),
          "sort numeric desc unnumbered last");
    t = QStringLiteral("a 1.5\nb 1.25\nc 2");
    check(applied(t, op(t, QStringLiteral("sort-numeric")))
              == QStringLiteral("b 1.25\na 1.5\nc 2"),
          "sort numeric decimals");
    t = QStringLiteral("x 9\ny 8\nz 7");
    check(applied(t, op(t, QStringLiteral("sort-numeric"), 0, 3))
              == t, "sort numeric selection scope single line");

    // Dedupe paragraphs (trimmed compare, trailing newline kept).
    t = QStringLiteral("one\n\ntwo\n\none\n\nthree\n");
    auto r = op(t, QStringLiteral("dedupe-paragraphs"));
    check(applied(t, r) == QStringLiteral("one\n\ntwo\n\nthree\n")
              && r.affected == 1, "dedupe paragraphs");
    t = QStringLiteral("one\n\n one \n\ntwo");
    check(applied(t, op(t, QStringLiteral("dedupe-paragraphs")))
              == QStringLiteral("one\n\ntwo"),
          "dedupe paragraphs trimmed compare");
    t = QStringLiteral("one\n\ntwo");
    check(!op(t, QStringLiteral("dedupe-paragraphs")).changed,
          "dedupe no duplicates unchanged");

    // Number paragraphs.
    t = QStringLiteral("alpha\nstill alpha\n\nbeta\n");
    check(applied(t, op(t, QStringLiteral("number-paragraphs")))
              == QStringLiteral("1. alpha\nstill alpha\n\n2. beta\n"),
          "number paragraphs");
    check(!op(QStringLiteral(" \n"),
              QStringLiteral("number-paragraphs")).ok,
          "number paragraphs blank refused");

    // Prefix / suffix lines: skip blank and already-affixed.
    t = QStringLiteral("one\n\n- two\nthree");
    r = op(t, QStringLiteral("prefix-lines"), 0, 0, 0,
           QStringLiteral("- "));
    check(applied(t, r)
              == QStringLiteral("- one\n\n- two\n- three")
              && r.affected == 2, "prefix bullet lines");
    check(!op(applied(t, r), QStringLiteral("prefix-lines"), 0, 0, 0,
              QStringLiteral("- ")).changed,
          "prefix re-run unchanged");
    t = QStringLiteral("int a\nint b;\n\nint c");
    check(applied(t, op(t, QStringLiteral("suffix-lines"), 0, 0, 0,
                        QStringLiteral(";")))
              == QStringLiteral("int a;\nint b;\n\nint c;"),
          "suffix semicolons");
    check(!op(t, QStringLiteral("prefix-lines")).ok,
          "prefix empty refused");
    check(!op(t, QStringLiteral("suffix-lines")).ok,
          "suffix empty refused");

    // Strip leading whitespace; trim blank edges.
    t = QStringLiteral("  a\n\tb\n\n  c");
    check(applied(t, op(t, QStringLiteral("strip-leading")))
              == QStringLiteral("a\nb\n\nc"), "strip leading");
    t = QStringLiteral("\n\nhello\n\nworld\n\n\n");
    check(applied(t, op(t, QStringLiteral("trim-blank-edges")))
              == QStringLiteral("hello\n\nworld\n"),
          "trim blank edges keeps interior + terminator");

    // Split sentences, paragraph breaks kept.
    t = QStringLiteral("One here. Two there! Really?\n\nNew para. End");
    check(applied(t, op(t, QStringLiteral("split-sentences")))
              == QStringLiteral(
                     "One here.\nTwo there!\nReally?\n\nNew para.\nEnd"),
          "split sentences");
    check(!op(QStringLiteral(""), QStringLiteral("split-sentences")).ok,
          "split sentences empty refused");
    // Abbreviations, initials, dotted forms and decimals do
    // not split; a real boundary after them still does.
    t = QStringLiteral(
        "Mr. Smith met Dr. Jones at 3.30 p.m. They talked. "
        "J. R. R. Tolkien wrote it, e.g. in a letter. Done!");
    check(applied(t, op(t, QStringLiteral("split-sentences")))
              == QStringLiteral(
                     "Mr. Smith met Dr. Jones at 3.30 p.m. They "
                     "talked.\nJ. R. R. Tolkien wrote it, e.g. in "
                     "a letter.\nDone!"),
          "split sentences abbreviations kept");
    t = QStringLiteral("See Fig. 3 and No. 5. Next one.");
    check(applied(t, op(t, QStringLiteral("split-sentences")))
              == QStringLiteral("See Fig. 3 and No. 5.\nNext one."),
          "split sentences fig/no kept");
    t = QStringLiteral("\"Hello.\" She left. Really? yes. End");
    check(applied(t, op(t, QStringLiteral("split-sentences")))
              == QStringLiteral(
                     "\"Hello.\"\nShe left.\nReally? yes.\nEnd"),
          "split sentences quotes and lowercase next");

    // Fold accents.
    t = QString::fromUtf8("Café Æsop ßtraße Łódź þing");
    check(applied(t, op(t, QStringLiteral("fold-accents")))
              == QStringLiteral("Cafe AEsop sstrasse Lodz thing"),
          "fold accents");
    // batch663: folding Latin accents must not rewrite other
    // scripts. The old whole-string KD decomposition split a
    // Hangul syllable into jamo and dropped Thai/Hindi
    // combining marks (they are letters, not accents), so
    // mixed text came back as different words.
    t = QStringLiteral("Café 한");
    check(applied(t, op(t, QStringLiteral("fold-accents")))
              == QStringLiteral("Cafe 한"),
          "fold accents keeps Hangul syllable");
    t = QStringLiteral("Café กำ क़");
    check(applied(t, op(t, QStringLiteral("fold-accents")))
              == QStringLiteral("Cafe กำ क़"),
          "fold accents keeps Thai/Hindi marks");
    // Latin still folds, precomposed or decomposed, including
    // Latin Extended Additional (Vietnamese stacked marks).
    t = QStringLiteral("Café Tiếng Việt");
    check(applied(t, op(t, QStringLiteral("fold-accents")))
              == QStringLiteral("Cafe Tieng Viet"),
          "fold accents decomposed/Vietnamese Latin");

    // Wrap at column: 40 works, out-of-range refused.
    t = QStringLiteral(
        "one two three four five six seven eight nine ten");
    r = op(t, QStringLiteral("wrap-column"), 0, 0, 20);
    check(r.ok && r.changed
              && applied(t, r).contains(QLatin1Char('\n')),
          "wrap at 20");
    for (const QString& line : applied(t, r).split(QLatin1Char('\n')))
        check(line.size() <= 20, "wrap lines within column");
    check(!op(t, QStringLiteral("wrap-column"), 0, 0, 10).ok,
          "wrap column too small refused");
    check(!op(t, QStringLiteral("wrap-column"), 0, 0, 500).ok,
          "wrap column too large refused");

    // Count occurrences: non-overlapping, case rules, empty.
    check(countOccurrences(QStringLiteral("aaa"),
                           QStringLiteral("aa")).count == 1,
          "count non-overlapping");
    auto occ = countOccurrences(QStringLiteral("Cat cat CAT dog"),
                                QStringLiteral("cat"));
    check(occ.count == 3 && occ.firstOffset == 0,
          "count case-insensitive");
    check(countOccurrences(QStringLiteral("Cat cat"),
                           QStringLiteral("cat"), true).count == 1,
          "count case-sensitive");
    check(countOccurrences(QStringLiteral("abc"), QString()).count == 0,
          "count empty needle zero");

    // Extract numbers: unique, order, identifiers excluded.
    auto nums = extractNumbers(QStringLiteral(
        "paid 12.50, tip 2, again 12.50, v2 build abc123, -4 and 90%"));
    check(nums.size() == 4 && nums[0].label == QStringLiteral("12.50")
              && nums[1].label == QStringLiteral("2")
              && nums[2].label == QStringLiteral("-4")
              && nums[3].label == QStringLiteral("90%"),
          "extract numbers unique/order/identifiers excluded");
    check(extractNumbers(QStringLiteral("no digits")).isEmpty(),
          "extract numbers none");

    // Extract dates: formats, validity, dedupe, order.
    auto dates = extractDates(QStringLiteral(
        "due 2026-12-19, bad 2026-02-30, met 3/4/2026, "
        "party 19 Dec 2026, launch Dec 19, 2026, again 2026-12-19"));
    check(dates.size() == 4
              && dates[0].label == QStringLiteral("2026-12-19")
              && dates[1].label == QStringLiteral("3/4/2026")
              && dates[2].label == QStringLiteral("19 Dec 2026")
              && dates[3].label == QStringLiteral("Dec 19, 2026"),
          "extract dates formats/valid/dedupe");
    check(extractDates(QStringLiteral("on 32/13/2026")).isEmpty(),
          "extract dates impossible refused");

    // Character codes: surrogate pair once, controls, truncation.
    auto codes = charCodes(QString::fromUtf8("aé\n"));
    check(codes.count == 3 && !codes.truncated
              && codes.report.contains(QStringLiteral("a  U+0061  97"))
              && codes.report.contains(QStringLiteral("U+00E9  233"))
              && codes.report.contains(QStringLiteral("\\n  U+000A  10")),
          "char codes basic");
    codes = charCodes(QString::fromUtf8("😀x"));
    check(codes.count == 2
              && codes.report.contains(QStringLiteral("U+1F600")),
          "char codes surrogate pair once");
    codes = charCodes(QString(300, QLatin1Char('x')));
    check(codes.count == 300 && codes.truncated
              && codes.report.count(QLatin1Char('\n')) == 255,
          "char codes truncation cap");

    // Go to percent: line-start snap, clamps.
    t = QStringLiteral("aaaa\nbbbb\ncccc\ndddd");
    check(offsetForPercent(t, 0) == 0, "percent 0");
    check(offsetForPercent(t, 100) == t.size(), "percent 100");
    check(offsetForPercent(t, 50) == 5, "percent 50 snaps to line start");
    check(offsetForPercent(t, 75) == 10, "percent 75 line start");
    check(offsetForPercent(t, 25) == 0, "percent 25 line start");
    check(offsetForPercent(t, 999) == t.size(), "percent clamp high");
    check(offsetForPercent(QString(), 50) == 0, "percent empty");

    // Lorem paragraphs.
    check(loremParagraphs(3).count(QStringLiteral("\n\n")) == 2,
          "lorem 3 paragraphs");
    check(loremParagraphs(0) == loremParagraphs(1),
          "lorem count clamped low");
    check(loremParagraphs(99).count(QStringLiteral("\n\n")) == 9,
          "lorem count clamped high");

    // Password: seeded pick, length, classes, charset, refusal.
    std::mt19937 rng(42);
    auto pick = [&](int n) {
        return int(std::uniform_int_distribution<int>(0, n - 1)(rng));
    };
    const QString pw = generatePassword(16, pick);
    check(pw.size() == 16, "password length");
    bool lo = false, up = false, dig = false, sym = false, amb = false;
    for (QChar c : pw) {
        lo = lo || c.isLower();
        up = up || c.isUpper();
        dig = dig || c.isDigit();
        sym = sym || QStringLiteral("!@#$%^&*()-_=+").contains(c);
        amb = amb || QStringLiteral("0O1lI").contains(c);
    }
    check(lo && up && dig && sym, "password all classes");
    check(!amb, "password no ambiguous chars");
    check(generatePassword(7, pick).isEmpty(),
          "password too short refused");
    check(generatePassword(129, pick).isEmpty(),
          "password too long refused");
    check(generatePassword(8, pick).size() == 8, "password minimum");

    // Checksums: known vectors, unknown algorithm refused.
    check(checksumHex(QStringLiteral("abc"), QStringLiteral("md5"))
              == QStringLiteral("900150983cd24fb0d6963f7d28e17f72"),
          "md5 vector");
    check(checksumHex(QStringLiteral("abc"), QStringLiteral("sha1"))
              == QStringLiteral(
                     "a9993e364706816aba3e25717850c26c9cd0d89d"),
          "sha1 vector");
    check(checksumHex(QStringLiteral("abc"), QStringLiteral("sha256"))
                  .size() == 64,
          "sha256 length");
    check(checksumHex(QStringLiteral("abc"), QStringLiteral("crc32"))
              .isEmpty(),
          "unknown checksum refused");

    // Unknown op refused.
    check(!op(t, QStringLiteral("frobnicate")).ok, "unknown op refused");

    std::printf("depth3: %d/%d checks passed\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
