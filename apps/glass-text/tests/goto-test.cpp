// Harness for src/goto.h Go to Line resolution: absolute and
// line:column jumps, relative +n/-n from the cursor line,
// clamping past either end (reported, not an error), invalid
// input refused with a message, empty/trailing-newline documents,
// and columns counting code points while offsets stay UTF-16.
#include "goto.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using textgoto::resolve;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString doc = QStringLiteral("alpha\nbeta\ngamma\ndelta");
    // offsets: alpha 0-4, \n5, beta 6-9, \n10, gamma 11-15, \n16, delta 17-21

    auto t = resolve(QStringLiteral("1"), doc, 17);
    check(t.ok && t.line == 1 && t.offset == 0 && t.lineEnd == 5
              && !t.hasColumn && !t.clamped && t.totalLines == 4,
          "line 1 is the document start");
    t = resolve(QStringLiteral("3"), doc, 0);
    check(t.ok && t.line == 3 && t.lineStart == 11 && t.lineEnd == 16
              && t.offset == 11,
          "line 3 spans gamma");
    t = resolve(QStringLiteral(" 2 : 3 "), doc, 0);
    check(t.ok && t.hasColumn && t.column == 3 && t.offset == 8,
          "line:column with spaces");
    t = resolve(QStringLiteral("2,5"), doc, 0);
    check(t.ok && t.column == 5 && t.offset == 10,
          "comma column, one past last char is line end");
    t = resolve(QStringLiteral("4"), doc, 0);
    check(t.ok && t.lineStart == 17 && t.lineEnd == 22,
          "last line without trailing newline");

    // Clamping is reported, never an error or a wild jump.
    t = resolve(QStringLiteral("999"), doc, 0);
    check(t.ok && t.line == 4 && t.clamped, "line past end clamps");
    t = resolve(QStringLiteral("999999999999999"), doc, 0);
    check(t.ok && t.line == 4 && t.clamped, "huge line saturates");
    t = resolve(QStringLiteral("1:99"), doc, 0);
    check(t.ok && t.column == 6 && t.offset == 5 && t.clamped,
          "column past line end clamps to line end");

    // Relative jumps anchor on the cursor's line.
    t = resolve(QStringLiteral("+2"), doc, 6); // cursor on line 2
    check(t.ok && t.line == 4 && !t.clamped, "+2 from line 2");
    t = resolve(QStringLiteral("-1"), doc, 11); // line 3
    check(t.ok && t.line == 2, "-1 from line 3");
    t = resolve(QStringLiteral("+99"), doc, 0);
    check(t.ok && t.line == 4 && t.clamped, "+99 clamps to last");
    t = resolve(QStringLiteral("-99"), doc, 17);
    check(t.ok && t.line == 1 && t.clamped, "-99 clamps to first");
    t = resolve(QStringLiteral("+0"), doc, 11);
    check(t.ok && t.line == 3, "+0 stays on the cursor line");

    // Invalid input: refused with a message, ok stays false.
    for (const char* bad : {"", "  ", "abc", "0", "1:0", "1:", ":3",
                            "1:2:3", "1.5", "+2:3", "12x", "-", "1 2"}) {
        t = resolve(QString::fromLatin1(bad), doc, 0);
        check(!t.ok && !t.error.isEmpty(), bad[0] ? bad : "(empty)");
    }

    // Empty document and trailing newline (final empty line).
    t = resolve(QStringLiteral("1"), QString(), 0);
    check(t.ok && t.totalLines == 1 && t.offset == 0 && t.lineEnd == 0,
          "empty document has one line");
    t = resolve(QStringLiteral("3"), QStringLiteral("a\nb\n"), 0);
    check(t.ok && t.totalLines == 3 && t.lineStart == 4
              && t.lineEnd == 4,
          "trailing newline makes a final empty line");

    // Columns count code points; offsets are UTF-16 units.
    const QString uni = QStringLiteral("a\U0001F600b\nnext");
    t = resolve(QStringLiteral("1:3"), uni, 0);
    check(t.ok && t.column == 3 && t.offset == 3,
          "emoji is one column, two UTF-16 units");
    t = resolve(QStringLiteral("1:4"), uni, 0);
    check(t.ok && t.offset == 4 && !t.clamped,
          "column after b is the line end");
    t = resolve(QStringLiteral("2"), uni, 0);
    check(t.ok && t.lineStart == 5, "line after emoji line");


    // Oversized pasted input is refused, not scanned/copied whole
    // on the GUI thread (batch493): a line:column target is tiny.
    t = resolve(QString(100000, QLatin1Char('9')), doc, 0);
    check(!t.ok && !t.error.isEmpty(), "100k-digit input refused");
    t = resolve(QString(127, QLatin1Char('0')) + QStringLiteral("1"),
                doc, 0);
    check(t.ok && t.line == 1, "128-char input still accepted");
    t = resolve(QString(128, QLatin1Char('0')) + QStringLiteral("1"),
                doc, 0);
    check(!t.ok, "129-char input refused");

    // CRLF: the \r is part of the line ending, not the line --
    // selecting the line or placing a column must not land on it.
    const QString crlf = QStringLiteral("ab\r\ncd\r\n");
    t = resolve(QStringLiteral("1"), crlf, 0);
    check(t.ok && t.totalLines == 3 && t.lineStart == 0
              && t.lineEnd == 2, "CRLF line 1 excludes the CR");
    t = resolve(QStringLiteral("1:3"), crlf, 0);
    check(t.ok && t.column == 3 && t.offset == 2 && !t.clamped,
          "CRLF column 3 is the visible line end");
    t = resolve(QStringLiteral("1:4"), crlf, 0);
    check(t.ok && t.column == 3 && t.offset == 2 && t.clamped,
          "CRLF column past visible end clamps, not onto CR");
    t = resolve(QStringLiteral("2"), crlf, 0);
    check(t.ok && t.lineStart == 4 && t.lineEnd == 6,
          "CRLF line 2 spans cd only");

    // lineAtOffset: in-place count, clamped offsets.
    check(textgoto::lineAtOffset(doc, 0) == 1, "offset 0 line 1");
    check(textgoto::lineAtOffset(doc, 5) == 1, "newline itself line 1");
    check(textgoto::lineAtOffset(doc, 6) == 2, "after newline line 2");
    check(textgoto::lineAtOffset(doc, 9999) == 4, "offset past end");
    check(textgoto::lineAtOffset(doc, -5) == 1, "negative offset");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
