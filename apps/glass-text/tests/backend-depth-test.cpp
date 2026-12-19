// Harness for the depth-batch backend surface (TextBackend
// wrappers over src/depth.h): depthOp dispatch, outline and
// bookmark variants, plain-string find/replace for all-tabs,
// hash, diff against disk, spell check (hunspell/aspell when
// installed, honest absence otherwise), PDF export, and the
// session snapshot round trip under a temp AppData dir.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QApplication>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static QVariantMap map(const QVariant& v) { return v.toMap(); }

int main(int argc, char** argv) {
    QTemporaryDir dataDir;
    qputenv("XDG_DATA_HOME", dataDir.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", dataDir.path().toUtf8());
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("TextEditorTest"));
    TextBackend doc;

    auto r = map(doc.depthOp(QStringLiteral("{\"a\":1}"), 0, 0,
                             QStringLiteral("json-format"), 0));
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("changed")).toBool(),
          "depthOp json-format dispatch");
    r = map(doc.depthOp(QStringLiteral("x"), 0, 0,
                        QStringLiteral("nope"), 0));
    check(!r.value(QStringLiteral("ok")).toBool(),
          "depthOp unknown op refused");

    const QVariantList outline = doc.outlineItems(
        QStringLiteral("# Head\n\ndef f():\n    pass\n"));
    check(outline.size() == 2
              && outline.at(1).toMap()
                         .value(QStringLiteral("title")).toString()
                     == QStringLiteral("f()"),
          "outlineItems variants");

    QVariantList marks = doc.bookmarkToggle({}, 4);
    marks = doc.bookmarkToggle(marks, 1);
    check(marks.size() == 2 && doc.bookmarkNext(marks, 1, false) == 4
              && doc.bookmarkNext(marks, 4, false) == 1,
          "bookmark variants wrap");

    check(doc.countInText(QStringLiteral("cat Cat CAT"),
                          QStringLiteral("cat"), false, false, true)
              == 3,
          "countInText whole-word case-folded");
    r = map(doc.replaceInText(QStringLiteral("a1 b2"),
                              QStringLiteral("([a-z])(\\d)"),
                              QStringLiteral("$2$1"), true, true,
                              false));
    check(r.value(QStringLiteral("count")).toInt() == 2
              && r.value(QStringLiteral("text")).toString()
                     == QStringLiteral("1a 2b"),
          "replaceInText regex captures");

    r = map(doc.hashText(QStringLiteral("abc")));
    check(r.value(QStringLiteral("sha256")).toString().startsWith(
              QStringLiteral("ba7816bf")),
          "hashText sha256");

    QTemporaryDir work;
    const QString path = work.path() + QStringLiteral("/note.txt");
    QFile f(path);
    check(f.open(QIODevice::WriteOnly), "temp file writable");
    f.write("one\ntwo\n");
    f.close();
    check(doc.fileExists(path)
              && !doc.fileExists(path + QStringLiteral(".gone")),
          "fileExists");
    r = map(doc.diffAgainstDisk(path, QStringLiteral("one\nTWO\n")));
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("added")).toInt() == 1
              && r.value(QStringLiteral("removed")).toInt() == 1,
          "diffAgainstDisk counts");
    r = map(doc.diffAgainstDisk(path + QStringLiteral(".gone"),
                                QStringLiteral("x")));
    check(!r.value(QStringLiteral("ok")).toBool(),
          "diffAgainstDisk missing file errors");

    r = map(doc.spellCheck(
        QStringLiteral("The quikc brown fox jumps over the lazy dog")));
    if (r.value(QStringLiteral("available")).toBool()) {
        bool found = false;
        for (const QVariant& v :
             r.value(QStringLiteral("words")).toList())
            if (v.toMap().value(QStringLiteral("word")).toString()
                == QStringLiteral("quikc"))
                found = true;
        check(found, "spellCheck flags the misspelling");
        std::printf("spell checker: %s\n",
                    qPrintable(r.value(QStringLiteral("checker"))
                                   .toString()));
    } else {
        check(!r.value(QStringLiteral("error")).toString().isEmpty(),
              "spellCheck absence is honest");
        std::printf("spell checker: none installed\n");
    }

    const QString pdf = work.path() + QStringLiteral("/out.pdf");
    QString longText;
    for (int i = 0; i < 120; ++i)
        longText += QStringLiteral("Line %1 of the export test.\n")
                        .arg(i);
    r = map(doc.exportPdf(pdf, longText, QStringLiteral("Test"), false));
    QFile pdfFile(pdf);
    check(r.value(QStringLiteral("ok")).toBool()
              && pdfFile.open(QIODevice::ReadOnly)
              && pdfFile.read(5) == QByteArray("%PDF-")
              && pdfFile.size() > 2000,
          "exportPdf writes a real multi-line PDF");

    doc.writeSession(QVariantList{
        QVariantMap{{QStringLiteral("path"), path},
                    {QStringLiteral("cursor"), 7},
                    {QStringLiteral("current"), true}}});
    const QVariantList session = doc.readSession();
    check(session.size() == 1
              && session.at(0).toMap()
                         .value(QStringLiteral("cursor")).toInt() == 7,
          "session write/read round trip");
    doc.clearSession();
    check(doc.readSession().isEmpty(), "session clear");

    // Depth batch 3 backend surface.
    r = map(doc.depth2Op(QStringLiteral("int a;"), 0, 0,
                         QStringLiteral("comment-toggle"), 0,
                         QStringLiteral("//")));
    check(r.value(QStringLiteral("replacement")).toString()
              == QStringLiteral("// int a;"),
          "depth2Op comment-toggle dispatch");
    check(doc.commentToken(QStringLiteral("x.py"))
                  == QStringLiteral("#")
              && doc.commentToken(QStringLiteral("x.md")).isEmpty(),
          "commentToken by extension");
    r = map(doc.expandSelection(QStringLiteral("hello world"), 2, 2));
    check(r.value(QStringLiteral("start")).toInt() == 0
              && r.value(QStringLiteral("end")).toInt() == 5,
          "expandSelection to word");
    check(doc.matchingBracket(QStringLiteral("a(b)c"), 1) == 3,
          "matchingBracket");
    r = map(doc.bracketCheck(QStringLiteral("(a]")));
    check(!r.value(QStringLiteral("balanced")).toBool(),
          "bracketCheck mismatch");
    check(doc.extractItems(QStringLiteral(
                  "see https://example.com and a@b.co"))
                  .size()
              == 2,
          "extractItems url+email");
    r = map(doc.detectIndentation(QStringLiteral("    a\n        b")));
    check(r.value(QStringLiteral("kind")).toString()
                  == QStringLiteral("spaces")
              && r.value(QStringLiteral("width")).toInt() == 4,
          "detectIndentation spaces 4");
    r = map(doc.readability(QStringLiteral("The cat sat. It ran.")));
    check(r.value(QStringLiteral("ok")).toBool()
              && r.value(QStringLiteral("words")).toInt() == 5,
          "readability counts");
    check(doc.newUuid().size() == 36 && !doc.loremIpsum().isEmpty(),
          "uuid + lorem");

    // Spell suggestions + remembered ignores (aspell here;
    // honest absence elsewhere, like spellCheck above).
    r = map(doc.spellSuggest(QStringLiteral("teh")));
    if (r.value(QStringLiteral("available")).toBool()) {
        check(r.value(QStringLiteral("suggestions"))
                  .toList()
                  .contains(QVariant(QStringLiteral("the"))),
              "spellSuggest offers 'the' for 'teh'");
        doc.ignoreSpellWord(QStringLiteral("quikc"));
        check(doc.ignoredSpellCount() == 1, "ignore remembered");
        r = map(doc.spellCheck(QStringLiteral("The quikc fox")));
        bool stillFlagged = false;
        for (const QVariant& v :
             r.value(QStringLiteral("words")).toList())
            if (v.toMap().value(QStringLiteral("word")).toString()
                == QStringLiteral("quikc"))
                stillFlagged = true;
        check(!stillFlagged, "ignored word no longer flagged");
        doc.clearIgnoredSpellWords();
        check(doc.ignoredSpellCount() == 0, "ignores cleared");
    } else {
        check(!r.value(QStringLiteral("error")).toString().isEmpty(),
              "spellSuggest absence is honest");
    }

    std::printf("backend-depth-test: %d/%d PASS\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
