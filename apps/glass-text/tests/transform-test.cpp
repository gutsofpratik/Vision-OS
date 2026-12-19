// Harness for src/transform.h: case ops (selection and
// word-at-cursor), cleanup line ops (whole-doc vs selected
// lines, final-newline terminator), join/unique/blank/reverse,
// indent/outdent/delete-line, ensure-final-newline, duplicate
// selection, select-line, and statistics. No phantom change:
// a transform that would produce identical text reports
// changed=false so QML records no undo step.
#include "transform.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using textxform::transform;
using textxform::Op;

static QString applied(const QString& text,
                       const textxform::Result& r) {
    return text.left(r.rangeStart) + r.replacement
        + text.mid(r.rangeEnd);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString doc = QStringLiteral("one  \ntwo\t\nthree");

    // Trim trailing whitespace, whole document (no selection).
    auto r = transform(doc, 0, 0, Op::TrimTrailing);
    check(r.changed && r.affected == 2
              && applied(doc, r) == QStringLiteral("one\ntwo\nthree"),
          "trim trailing whole doc");
    r = transform(QStringLiteral("one\ntwo"), 0, 0, Op::TrimTrailing);
    check(!r.changed && r.affected == 0, "trim clean doc: no change");
    // Selected lines only.
    r = transform(doc, 0, 3, Op::TrimTrailing);
    check(applied(doc, r) == QStringLiteral("one\ntwo\t\nthree")
              && r.lineCount == 1,
          "trim selected line only");

    // Tabs -> spaces honours tab stops; spaces -> tabs is
    // leading-indentation only.
    r = transform(QStringLiteral("a\tb\n\tc"), 0, 0,
                  Op::TabsToSpaces, 4);
    check(applied(QStringLiteral("a\tb\n\tc"), r)
              == QStringLiteral("a   b\n    c"),
          "tabs to spaces at tab stops");
    r = transform(QStringLiteral("        x\n    y  z"), 0, 0,
                  Op::SpacesToTabs, 4);
    check(applied(QStringLiteral("        x\n    y  z"), r)
              == QStringLiteral("\t\tx\n\ty  z"),
          "leading spaces to tabs, interior kept");
    r = transform(QStringLiteral("  x"), 0, 0, Op::SpacesToTabs, 4);
    check(!r.changed, "partial indent not converted");

    // Case: selection, word at cursor, title apostrophes,
    // sentence after terminators.
    const QString prose = QStringLiteral("hello WORLD. don't STOP");
    r = transform(prose, 0, 5, Op::Upper);
    check(applied(prose, r)
              == QStringLiteral("HELLO WORLD. don't STOP"),
          "upper selection");
    r = transform(prose, 8, 8, Op::Lower); // inside WORLD
    check(applied(prose, r)
              == QStringLiteral("hello world. don't STOP")
              && r.selectionStart == 6 && r.selectionEnd == 11,
          "lower word at cursor, word stays selected");
    r = transform(prose, 0, int(prose.size()), Op::Title);
    check(applied(prose, r)
              == QStringLiteral("Hello World. Don't Stop"),
          "title case keeps don't intact");
    r = transform(prose, 0, int(prose.size()), Op::Sentence);
    check(applied(prose, r)
              == QStringLiteral("Hello world. Don't stop"),
          "sentence case");
    r = transform(QStringLiteral("a  b"), 2, 2, Op::Upper);
    check(!r.changed, "case with no word at cursor: no change");

    // Join: selected lines, cursor line + next, last line.
    const QString lines = QStringLiteral("one\n  two  \nthree");
    r = transform(lines, 0, 9, Op::JoinLines);
    check(applied(lines, r) == QStringLiteral("one two\nthree"),
          "join selected lines trimmed");
    r = transform(lines, 1, 1, Op::JoinLines);
    check(applied(lines, r) == QStringLiteral("one two\nthree"),
          "join cursor line with next");
    r = transform(lines, 15, 15, Op::JoinLines);
    check(!r.changed, "join on last line: no change");

    // Unique / squeeze / remove blank / reverse, terminator kept.
    const QString dup = QStringLiteral("a\nb\na\nc\nb\n");
    r = transform(dup, 0, 0, Op::UniqueLines);
    check(applied(dup, r) == QStringLiteral("a\nb\nc\n")
              && r.affected == 2,
          "unique lines keep first, terminator kept");
    const QString blanks = QStringLiteral("a\n\n\n  \nb\n\nc");
    r = transform(blanks, 0, 0, Op::SqueezeBlank);
    check(applied(blanks, r) == QStringLiteral("a\n\nb\n\nc"),
          "squeeze blank lines to one");
    r = transform(blanks, 0, 0, Op::RemoveBlank);
    check(applied(blanks, r) == QStringLiteral("a\nb\nc"),
          "remove blank lines");
    r = transform(QStringLiteral("a\nb\nc\n"), 0, 0,
                  Op::ReverseLines);
    check(applied(QStringLiteral("a\nb\nc\n"), r)
              == QStringLiteral("c\nb\na\n"),
          "reverse lines, terminator stays");
    r = transform(QStringLiteral("only"), 0, 0, Op::ReverseLines);
    check(!r.changed, "reverse one line: no change");

    // Indent / outdent: cursor line, blank lines untouched,
    // tab outdent, partial-space outdent.
    const QString code = QStringLiteral("x\n\ny");
    r = transform(code, 0, 3, Op::Indent, 4);
    check(applied(code, r) == QStringLiteral("    x\n\ny")
              && r.affected == 1,
          "indent skips blank line");
    r = transform(QStringLiteral("\tx\n  y"), 0, 5, Op::Outdent, 4);
    check(applied(QStringLiteral("\tx\n  y"), r)
              == QStringLiteral("x\ny"),
          "outdent tab and partial spaces");

    // Delete line: middle, last without terminator, selected.
    r = transform(lines, 5, 5, Op::DeleteLine);
    check(applied(lines, r) == QStringLiteral("one\nthree"),
          "delete cursor line");
    r = transform(QStringLiteral("one\ntwo"), 5, 5, Op::DeleteLine);
    check(applied(QStringLiteral("one\ntwo"), r)
              == QStringLiteral("one"),
          "delete last line takes preceding newline");
    r = transform(QStringLiteral("one\ntwo\n"), 5, 5, Op::DeleteLine);
    check(applied(QStringLiteral("one\ntwo\n"), r)
              == QStringLiteral("one\n"),
          "delete last line with terminator");

    // Ensure final newline.
    r = transform(QStringLiteral("abc"), 1, 1,
                  Op::EnsureFinalNewline);
    check(r.changed && applied(QStringLiteral("abc"), r)
              == QStringLiteral("abc\n"),
          "ensure final newline adds one");
    r = transform(QStringLiteral("abc\n"), 0, 0,
                  Op::EnsureFinalNewline);
    check(!r.changed, "ensure final newline already there");
    r = transform(QString(), 0, 0, Op::EnsureFinalNewline);
    check(!r.changed, "ensure final newline empty doc");

    // Duplicate selection / word; select line.
    r = textxform::duplicateSelection(prose, 0, 5);
    check(r.changed && applied(prose, r).startsWith(
              QStringLiteral("hellohello"))
              && r.selectionStart == 5 && r.selectionEnd == 10,
          "duplicate selection selects the copy");
    r = textxform::duplicateSelection(prose, 2, 2);
    check(applied(prose, r).startsWith(QStringLiteral("hellohello")),
          "duplicate word at cursor");
    r = textxform::duplicateSelection(QStringLiteral("a  b"), 2, 2);
    check(!r.changed, "duplicate with no word: no change");
    int ls = -1, le = -1;
    textxform::selectLineRange(lines, 6, ls, le);
    check(lines.mid(ls, le - ls) == QStringLiteral("  two  "),
          "select line range");

    // Statistics.
    auto s = textxform::stats(
        QStringLiteral("Hello world. How are you?\n\nSecond para here"));
    check(s.words == 8 && s.paragraphs == 2 && s.sentences == 2
              && s.lines == 3,
          "stats words/paragraphs/sentences/lines");
    check(s.charactersNoSpaces == s.characters - 8,
          "stats characters without spaces");
    check(s.longestLine == 25, "stats longest line");
    s = textxform::stats(QString());
    check(s.words == 0 && s.lines == 0 && s.readingMinutes == 0,
          "stats empty");
    s = textxform::stats(QStringLiteral("one two\n"));
    check(s.lines == 1 && s.words == 2,
          "stats trailing newline is terminator");

    std::printf("transform-test: %d/%d PASS\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
