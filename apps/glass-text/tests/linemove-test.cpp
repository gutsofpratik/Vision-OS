// Harness for src/linemove.h Move / Duplicate Lines: cursor
// line and selection-block scope (expanding to whole lines, a
// selection ending at a line start excludes that line), column
// preservation, document edges (no phantom change), the final
// newline as terminator in every swap/duplicate shape, blank
// lines, and clamped/reversed selection offsets.
#include "linemove.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using textmove::moveLines;
using textmove::Op;

// Apply a result the way QML does (replaceRange over the range).
static QString applied(const QString& text,
                       const textmove::Result& r) {
    return text.left(r.rangeStart) + r.replacement
        + text.mid(r.rangeEnd);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString doc = QStringLiteral("one\ntwo\nthree");

    // Cursor line moves, column preserved.
    auto r = moveLines(doc, 5, 5, Op::Up); // "two", column 1
    check(r.changed && r.lineCount == 1
              && applied(doc, r) == QStringLiteral("two\none\nthree"),
          "move cursor line up");
    check(r.selectionStart == 1 && r.selectionEnd == 1,
          "column preserved moving up");
    r = moveLines(doc, 5, 5, Op::Down);
    check(applied(doc, r) == QStringLiteral("one\nthree\ntwo"),
          "move cursor line down over last line, no newline invented");
    check(r.selectionStart == 11 && r.selectionEnd == 11,
          "column preserved moving down");

    // Edges: no change, so no phantom undo step.
    r = moveLines(doc, 1, 1, Op::Up);
    check(!r.changed && r.selectionStart == 1,
          "first line up is unchanged");
    r = moveLines(doc, 10, 10, Op::Down);
    check(!r.changed && r.selectionStart == 10,
          "last line down is unchanged");
    const QString terminated = QStringLiteral("one\ntwo\n");
    r = moveLines(terminated, 5, 5, Op::Down);
    check(!r.changed,
          "trailing newline is a terminator, not a line below");
    r = moveLines(terminated, 5, 5, Op::Up);
    check(applied(terminated, r) == QStringLiteral("two\none\n"),
          "move up keeps the final newline at the end");

    // Selection block: expands to whole lines and stays selected.
    const QString four = QStringLiteral("a\nb\nc\nd");
    r = moveLines(four, 2, 5, Op::Down); // b..c
    check(r.changed && r.lineCount == 2
              && applied(four, r) == QStringLiteral("a\nd\nb\nc"),
          "selected block moves down over last line");
    check(r.selectionStart == 4 && r.selectionEnd == 7,
          "moved block stays selected");
    r = moveLines(four, 2, 6, Op::Up); // b\nc\n : ends at d start
    check(r.lineCount == 2
              && applied(four, r) == QStringLiteral("b\nc\na\nd"),
          "selection ending at a line start excludes that line");
    r = moveLines(four, 0, 3, Op::Up);
    check(!r.changed, "block at the top cannot move up");
    r = moveLines(four, 4, 7, Op::Down);
    check(!r.changed, "block at the bottom cannot move down");

    // Blank lines are lines.
    const QString blanks = QStringLiteral("a\n\nb");
    r = moveLines(blanks, 2, 2, Op::Down);
    check(applied(blanks, r) == QStringLiteral("a\nb\n"),
          "blank line moves down");
    r = moveLines(blanks, 3, 3, Op::Up);
    check(applied(blanks, r) == QStringLiteral("a\nb\n"),
          "line moves up over a blank line");

    // Duplicate: copy below / above, selection lands on the copy.
    r = moveLines(doc, 5, 5, Op::DuplicateDown);
    check(r.changed
              && applied(doc, r)
                     == QStringLiteral("one\ntwo\ntwo\nthree"),
          "duplicate cursor line below");
    check(r.selectionStart == 9 && r.selectionEnd == 9,
          "cursor lands in the copy, column kept");
    r = moveLines(doc, 5, 5, Op::DuplicateUp);
    check(applied(doc, r) == QStringLiteral("one\ntwo\ntwo\nthree")
              && r.selectionStart == 5,
          "duplicate above lands on the upper copy");
    r = moveLines(doc, 10, 10, Op::DuplicateDown);
    check(applied(doc, r)
              == QStringLiteral("one\ntwo\nthree\nthree"),
          "duplicating the last line invents no final newline");
    r = moveLines(terminated, 5, 5, Op::DuplicateDown);
    check(applied(terminated, r)
              == QStringLiteral("one\ntwo\ntwo\n"),
          "duplicating before a final newline keeps it final");
    r = moveLines(four, 2, 5, Op::DuplicateDown); // b\nc
    check(r.lineCount == 2
              && applied(four, r)
                     == QStringLiteral("a\nb\nc\nb\nc\nd")
              && r.selectionStart == 6 && r.selectionEnd == 9,
          "duplicate selected block below, copy selected");

    // Degenerate documents and offsets.
    r = moveLines(QString(), 0, 0, Op::DuplicateDown);
    check(r.changed && applied(QString(), r) == QStringLiteral("\n"),
          "duplicating the empty line adds one empty line");
    r = moveLines(QStringLiteral("only"), 2, 2, Op::Up);
    check(!r.changed, "single line cannot move up");
    r = moveLines(doc, 99, -5, Op::Up); // reversed + out of range
    check(r.lineCount == 3 && !r.changed,
          "clamped reversed selection is the whole document");
    r = moveLines(doc, 4, 4, Op::DuplicateDown);
    check(applied(doc, r) == QStringLiteral("one\ntwo\ntwo\nthree")
              && r.selectionStart == 8,
          "cursor at line start duplicates with column 0");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
