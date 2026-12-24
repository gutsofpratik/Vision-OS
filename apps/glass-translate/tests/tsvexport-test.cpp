// Security batch421: Translate TSV exports (history/favourites
// list, flashcards, glossary) must not let stored source/target
// text forge extra rows/cells or become spreadsheet formulas.
// Stored text is untrusted: pasted/imported/OCR/clipboard input,
// online translation results, and imported list/glossary files.
#include "backend.h"
#include <QGuiApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
    else std::printf("ok: %s\n", what);
}

// Every data line must have exactly `cells` tab-separated cells,
// no CR anywhere, and no cell whose first non-space character
// starts a spreadsheet formula/DDE payload (= + - @ | %).
static bool tsvSafe(const QString& tsv, int cells, int dataLines) {
    if (tsv.contains(QLatin1Char('\r'))) return false;
    const QStringList lines =
        tsv.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.size() != dataLines + 1) return false; // + header
    for (int i = 1; i < lines.size(); ++i) {
        const QStringList parts = lines[i].split(QLatin1Char('\t'));
        if (parts.size() != cells) return false;
        for (const QString& cell : parts) {
            const QString t = cell.trimmed();
            if (!t.isEmpty()
                && QStringLiteral("=+-@|%").contains(t.at(0)))
                return false;
        }
    }
    return true;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS-test"));
    app.setApplicationName(QStringLiteral("glass-translate-tsv-test"));
    TranslateBackend b;
    b.clearHistory();
    b.clearFavourites();
    b.clearGlossary();

    // Hostile stored rows: formula-leading source, tab/CR/LF in
    // target forging a second row whose first cell is a formula.
    b.recordHistory(QStringLiteral("=2+5"),
                    QStringLiteral("x\ty\r\n=evil\tforged"),
                    QStringLiteral("en"), QStringLiteral("hi"));
    b.recordHistory(QStringLiteral("hello"),
                    QString::fromUtf8("नमस्ते"),
                    QStringLiteral("en"), QStringLiteral("hi"));
    check(tsvSafe(b.exportList(QStringLiteral("history"),
                               QStringLiteral("tsv")), 4, 2),
          "history TSV: no forged row/cell, no formula cell");
    check(b.exportList(QStringLiteral("history"),
                       QStringLiteral("tsv"))
              .contains(QStringLiteral("hello")),
          "history TSV: normal row preserved");

    b.toggleFavourite(QStringLiteral("hello\r=2+5\tforged"),
                      QStringLiteral("@SUM(1+1)"),
                      QStringLiteral("en"), QStringLiteral("hi"));
    check(tsvSafe(b.exportList(QStringLiteral("favourites"),
                               QStringLiteral("tsv")), 4, 1),
          "favourites TSV: no forged row/cell, no formula cell");
    check(tsvSafe(b.exportFlashcards(), 9, 1),
          "flashcards TSV: no forged row/cell, no formula cell");

    b.addGlossaryEntry(QStringLiteral("=formula"),
                       QStringLiteral("@evil"),
                       QStringLiteral("-2+3"),
                       QStringLiteral("|pipe"),
                       QStringLiteral("%percent"));
    check(tsvSafe(b.exportGlossary(), 5, 1),
          "glossary TSV: no formula cell");

    // The readable text export is not a spreadsheet format and
    // keeps the user's words verbatim.
    check(b.exportList(QStringLiteral("history"))
              .contains(QStringLiteral("=2+5")),
          "text export keeps words verbatim");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    if (!failures) std::printf("ALL PASS\n");
    return failures ? 1 : 0;
}
