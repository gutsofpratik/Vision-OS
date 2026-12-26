// Harness for src/linesort.h Sort Lines: whole-document and
// selection scope (expanding to whole lines, a selection ending
// at a line start excludes that line), case-folded natural
// order (item2 before item10), stability in both directions,
// trailing-newline preservation, blank lines, already-sorted
// reporting (no phantom undo step), and clamped/reversed
// selection offsets.
#include "linesort.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using textsort::sortLines;

// Apply a result the way QML does (replaceRange over the range).
static QString applied(const QString& text, const textsort::Result& r) {
    return text.left(r.rangeStart) + r.replacement + text.mid(r.rangeEnd);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // No selection sorts the whole document, both directions.
    const QString doc = QStringLiteral("banana\nApple\ncherry");
    auto r = sortLines(doc, 3, 3, false);
    check(r.changed && r.lineCount == 3
              && applied(doc, r) == QStringLiteral("Apple\nbanana\ncherry"),
          "whole doc ascending, case-folded");
    check(r.selectionStart == 0
              && r.selectionEnd == int(doc.size()),
          "selection afterwards covers the sorted lines");
    r = sortLines(doc, 0, 0, true);
    check(applied(doc, r) == QStringLiteral("cherry\nbanana\nApple"),
          "whole doc descending");

    // Natural numeric order, not lexicographic.
    const QString nums = QStringLiteral("item10\nitem2\nitem1\nitem20");
    r = sortLines(nums, 0, 0, false);
    check(applied(nums, r)
              == QStringLiteral("item1\nitem2\nitem10\nitem20"),
          "item2 before item10");
    const QString zeros = QStringLiteral("a1b\na01a\na1a");
    r = sortLines(zeros, 0, 0, false);
    check(applied(zeros, r) == QStringLiteral("a01a\na1a\na1b"),
          "a01 and a1 tie on value, following text decides, stable");

    // Non-ASCII decimal digits compare by value too, not by
    // code point: Arabic-Indic two (U+0662) sorts before 3,
    // and a leading Arabic-Indic zero (U+0660) is a zero.
    const QString arabic = QStringLiteral(
        "item3\nitem\u0662\nitem10");
    r = sortLines(arabic, 0, 0, false);
    check(applied(arabic, r)
              == QStringLiteral("item\u0662\nitem3\nitem10"),
          "Arabic-Indic digit sorts by value, not code point");
    const QString arabicZero = QStringLiteral(
        "x2b\nx\u0660\u0662a");
    r = sortLines(arabicZero, 0, 0, false);
    check(applied(arabicZero, r)
              == QStringLiteral("x\u0660\u0662a\nx2b"),
          "leading non-ASCII zero ties on value, text decides");
    r = sortLines(arabic, 0, 0, true);
    check(applied(arabic, r)
              == QStringLiteral("item10\nitem3\nitem\u0662"),
          "Arabic-Indic digit descending by value");

    // Stability: equal-folded lines keep input order ascending
    // AND descending (descending is not a plain reversal).
    const QString dup = QStringLiteral("b\nA\na\nB");
    r = sortLines(dup, 0, 0, false);
    check(applied(dup, r) == QStringLiteral("A\na\nb\nB"),
          "stable ascending for a/A and b/B");
    r = sortLines(dup, 0, 0, true);
    check(applied(dup, r) == QStringLiteral("b\nB\nA\na"),
          "stable descending, not reversed ascending");

    // A final newline is a terminator: it stays at the end
    // instead of sorting to the top as an empty line.
    const QString term = QStringLiteral("pear\napple\n");
    r = sortLines(term, 0, 0, false);
    check(r.lineCount == 2
              && applied(term, r) == QStringLiteral("apple\npear\n")
              && r.selectionEnd == 10,
          "trailing newline preserved, not a sorted line");
    // Interior blank lines are real lines and sort first.
    const QString blanks = QStringLiteral("pear\n\napple");
    r = sortLines(blanks, 0, 0, false);
    check(r.lineCount == 3
              && applied(blanks, r) == QStringLiteral("\napple\npear"),
          "interior blank line sorts first ascending");
    r = sortLines(blanks, 0, 0, true);
    check(applied(blanks, r) == QStringLiteral("pear\napple\n"),
          "interior blank line sorts last descending");

    // Selection scope expands to whole lines and leaves the
    // rest of the document untouched.
    const QString scoped = QStringLiteral("head\nzebra\nmango\napple\ntail");
    // offsets: head 0-3, zebra 5-9, mango 11-15, apple 17-21, tail 23-26
    r = sortLines(scoped, 12, 19, false); // mid-mango to mid-apple
    check(r.lineCount == 2 && r.rangeStart == 11
              && applied(scoped, r)
                     == QStringLiteral("head\nzebra\napple\nmango\ntail"),
          "partial selection expands to its lines only");
    // Selection ending exactly at a line start excludes it.
    r = sortLines(scoped, 5, 17, false); // zebra..mango, ends at apple
    check(r.lineCount == 2
              && applied(scoped, r)
                     == QStringLiteral("head\nmango\nzebra\napple\ntail"),
          "selection ending at line start excludes that line");
    // Reversed and out-of-range offsets clamp instead of failing.
    r = sortLines(scoped, 19, 12, false);
    check(applied(scoped, r)
              == QStringLiteral("head\nzebra\napple\nmango\ntail"),
          "reversed selection sorts the same block");
    r = sortLines(scoped, -50, 9999, false);
    check(applied(scoped, r)
              == QStringLiteral("apple\nhead\nmango\ntail\nzebra"),
          "out-of-range selection clamps to the document");

    // Already sorted: changed=false so no undo step is recorded.
    r = sortLines(QStringLiteral("apple\nbanana\ncherry"), 0, 0, false);
    check(!r.changed && r.lineCount == 3, "already ascending");
    r = sortLines(QStringLiteral("cherry\nbanana\napple"), 0, 0, true);
    check(!r.changed, "already descending");
    r = sortLines(QStringLiteral("only"), 2, 2, false);
    check(!r.changed && r.lineCount == 1, "single line, nothing to sort");
    r = sortLines(QString(), 0, 0, false);
    check(!r.changed && r.lineCount == 1 && r.replacement.isEmpty(),
          "empty document");
    r = sortLines(scoped, 6, 8, false); // inside one line
    check(!r.changed && r.lineCount == 1
              && r.selectionStart == 5 && r.selectionEnd == 10,
          "selection inside one line selects that line, no change");

    // Prefix and Unicode ordering.
    const QString uni = QStringLiteral("applepie\napple\néclair\nzebra");
    r = sortLines(uni, 0, 0, false);
    check(applied(uni, r)
              == QStringLiteral("apple\napplepie\nzebra\néclair"),
          "prefix first, accented after z by code point");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
