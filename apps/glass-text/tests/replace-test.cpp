// Backend harness: undoable find/replace on a real QTextDocument
// (the backend also accepts the QQuickTextDocument the QML editor
// exposes; both resolve to this same QTextDocument). Replace
// All must be ONE undo step, matches non-overlapping, a replacement
// containing the needle never rescanned, and the match count must
// equal what Replace All replaces. Run via tests/run-replace-test.sh.
#include "backend.h"
#include <QGuiApplication>
#include <QTextDocument>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}

int main(int argc, char* argv[]) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("glass-test"));
    QGuiApplication::setApplicationName(QStringLiteral("glass-text-test"));
    TextBackend doc;
    QTextDocument document;
    QTextDocument* text = &document;
    auto setText = [&](const QString& s) {
        text->setPlainText(s);
        text->clearUndoRedoStacks();
    };
    auto replaceAll = [&](const QString& needle, const QString& repl,
                          bool matchCase) {
        return doc.replaceAll(text, needle, repl, matchCase).toMap();
    };

    // Replace All: every match, then ONE undo restores the original
    // and redo replays the whole replacement.
    {
        setText(QStringLiteral("cat dog cat\nCAT cat"));
        check(doc.countMatches(text, "cat", false) == 4,
              "count: case-insensitive finds 4");
        check(doc.countMatches(text, "cat", true) == 3,
              "count: match-case finds 3");
        QVariantMap r = replaceAll("cat", "fox", false);
        check(r.value("ok").toBool() && r.value("count").toInt() == 4
                  && text->toPlainText()
                         == QStringLiteral("fox dog fox\nfox fox"),
              "replace all: 4 replaced across lines, got '"
                  + text->toPlainText() + "'");
        check(text->isUndoAvailable(), "undo available after replace all");
        text->undo();
        check(text->toPlainText() == QStringLiteral("cat dog cat\nCAT cat")
                  && !text->isUndoAvailable(),
              "one undo restores the whole document (single step)");
        check(text->isRedoAvailable(), "redo available after undo");
        text->redo();
        check(text->toPlainText() == QStringLiteral("fox dog fox\nfox fox"),
              "redo replays the whole replace all");
    }
    // Non-overlapping: "aa" in "aaa" is one match, and the count
    // label agrees with what gets replaced.
    {
        setText(QStringLiteral("aaa"));
        check(doc.countMatches(text, "aa", true) == 1,
              "overlap: count is non-overlapping (1, not 2)");
        QVariantMap r = replaceAll("aa", "b", true);
        check(r.value("count").toInt() == 1
                  && text->toPlainText() == QStringLiteral("ba"),
              "overlap: replace all replaces exactly the counted match");
    }
    // A replacement containing the needle is not rescanned.
    {
        setText(QStringLiteral("a a"));
        QVariantMap r = replaceAll("a", "aa", true);
        check(r.value("count").toInt() == 2
                  && text->toPlainText() == QStringLiteral("aa aa"),
              "replacement containing needle terminates, no rescan");
        text->undo();
        check(text->toPlainText() == QStringLiteral("a a"),
              "undo after needle-in-replacement restores original");
    }
    // Length-changing replacement keeps later offsets honest.
    {
        setText(QStringLiteral("x--x--x"));
        replaceAll("x", "longer", true);
        check(text->toPlainText() == QStringLiteral("longer--longer--longer"),
              "longer replacement: later matches still land correctly");
    }
    // No match / empty needle: document and undo stack untouched.
    {
        setText(QStringLiteral("hello"));
        QVariantMap r = replaceAll("zzz", "q", true);
        check(r.value("ok").toBool() && r.value("count").toInt() == 0
                  && text->toPlainText() == QStringLiteral("hello")
                  && !text->isUndoAvailable(),
              "no match: ok, 0 replaced, no undo step invented");
        check(!replaceAll("", "q", true).value("ok").toBool(),
              "empty needle refused");
        check(!doc.replaceAll(nullptr, "a", "b", true)
                   .toMap().value("ok").toBool(),
              "null document refused");
    }
    // Replace one range (the Replace button): also one undo step,
    // bounds checked against the real document length.
    {
        setText(QStringLiteral("one two one"));
        QVariantMap r = doc.replaceRange(text, 4, 7, "2").toMap();
        check(r.value("ok").toBool()
                  && text->toPlainText() == QStringLiteral("one 2 one"),
              "replace range: selection replaced");
        text->undo();
        check(text->toPlainText() == QStringLiteral("one two one"),
              "replace range: one undo restores");
        check(!doc.replaceRange(text, 4, 999, "x")
                   .toMap().value("ok").toBool()
                  && !doc.replaceRange(text, -1, 2, "x")
                          .toMap().value("ok").toBool(),
              "replace range: out-of-bounds refused, nothing written");
        check(text->toPlainText() == QStringLiteral("one two one"),
              "replace range: refusals leave text untouched");
    }

    // Find next/previous: same matches as count/replace, wrapping.
    {
        setText(QStringLiteral("cat dog CAT cat"));
        check(doc.findMatch(text, "cat", 0, false, false) == 0
                  && doc.findMatch(text, "cat", 3, false, false) == 8
                  && doc.findMatch(text, "cat", 15, false, false) == 0,
              "find next: forward, then wraps to first");
        check(doc.findMatch(text, "cat", 12, true, false) == 8
                  && doc.findMatch(text, "cat", 0, true, false) == 12,
              "find previous: backward, then wraps to last");
        check(doc.findMatch(text, "cat", 3, false, true) == 12
                  && doc.findMatch(text, "zzz", 0, false, false) == -1
                  && doc.findMatch(text, "", 0, false, false) == -1,
              "find: match-case honoured, absent/empty is -1");
    }


    // Find options: regex with captures, whole word, selection
    // scope, invalid pattern, preview sample. Count, find,
    // preview and Replace All share the one match engine.
    {
        setText(QStringLiteral("item2 item10 item2x"));
        check(doc.countMatchesEx(text, "item\\d+", true, true,
                                 false, 0, -1) == 3,
              "regex count: \\d+ matches 3");
        check(doc.countMatchesEx(text, "item2", true, false,
                                 true, 0, -1) == 1,
              "whole word: item2x excluded");
        check(doc.countMatchesEx(text, "item", true, false,
                                 false, 6, 12) == 1,
              "find in selection scope counts inside only");
        QVariantMap pv = doc.replacePreview(
            text, "(item)(\\d+)", "$2-$1 $$", true, true,
            false, 0, -1).toMap();
        check(pv.value("ok").toBool()
                  && pv.value("count").toInt() == 3
                  && pv.value("sample").toString()
                         == QStringLiteral("2-item $"),
              "regex preview: count + first expanded sample");
        QVariantMap r = doc.replaceAllEx(
            text, "(item)(\\d+)", "$2$1", true, true,
            false, 0, -1).toMap();
        check(r.value("count").toInt() == 3
                  && text->toPlainText()
                         == QStringLiteral("2item 10item 2itemx"),
              "regex replace all expands $1/$2, got '"
                  + text->toPlainText() + "'");
        text->undo();
        check(text->toPlainText()
                  == QStringLiteral("item2 item10 item2x"),
              "regex replace all is one undo step");
        check(!doc.findError("(", true).isEmpty()
                  && doc.findError("(", false).isEmpty()
                  && doc.findError("a+", true).isEmpty(),
              "invalid regex reported, plain text never errors");
        r = doc.replaceAllEx(text, "(", "x", true, true,
                             false, 0, -1).toMap();
        check(!r.value("ok").toBool()
                  && text->toPlainText()
                         == QStringLiteral("item2 item10 item2x"),
              "invalid regex replace refused, text untouched");
        // Scoped replace touches only the scope.
        setText(QStringLiteral("cat cat cat"));
        r = doc.replaceAllEx(text, "cat", "fox", true, false,
                             false, 4, 7).toMap();
        check(r.value("count").toInt() == 1
                  && text->toPlainText()
                         == QStringLiteral("cat fox cat"),
              "scoped replace all stays in selection");
        // Plain replace never expands $.
        setText(QStringLiteral("a a"));
        doc.replaceAllEx(text, "a", "$1", true, false,
                         false, 0, -1);
        check(text->toPlainText() == QStringLiteral("$1 $1"),
              "plain replacement keeps $1 literal");
        // Multiline anchors.
        setText(QStringLiteral("one\ntwo\nthree"));
        check(doc.countMatchesEx(text, "^t", true, true,
                                 false, 0, -1) == 2,
              "regex ^ anchors at line starts");
    }

    std::printf("%s (%d failure(s))\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
