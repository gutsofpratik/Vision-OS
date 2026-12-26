// Backend batch939: Files name search (filter + saved search)
// compared contains(CaseInsensitive) only, so "cafe" never
// found "Café budget.pdf", "2026 report" missed
// "Report 2026.pdf", and a composed query missed a decomposed
// filename. Exercises the real SavedSearch::matches().
#include "savedsearch.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <cstdio>

static int failures = 0;
static void check(const char* label, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) ++failures;
}
static bool hits(const QString& fileName, const QString& query) {
    SavedSearch::Criteria c;
    c.name = QStringLiteral("t");
    c.scope = QStringLiteral("/");
    c.query = query;
    return SavedSearch::matches(QFileInfo(QStringLiteral("/") + fileName), c,
                                QDateTime::currentDateTime(), {});
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    check("cafe finds Café", hits(QStringLiteral("Café budget.pdf"),
                                  QStringLiteral("cafe")));
    check("zoe finds Zoë", hits(QStringLiteral("Zoë.txt"),
                                QStringLiteral("zoe")));
    check("sao paulo finds São Paulo",
          hits(QStringLiteral("São Paulo Guide.pdf"),
               QStringLiteral("sao paulo")));
    check("token order free", hits(QStringLiteral("Report 2026.pdf"),
                                   QStringLiteral("2026 report")));
    check("double space ok", hits(QStringLiteral("Report 2026.pdf"),
                                  QStringLiteral("report  2026")));
    check("composed query, decomposed name",
          hits(QStringLiteral("Cafe\u0301 notes.txt"),
               QStringLiteral("café")));
    check("resume finds Résumé", hits(QStringLiteral("Résumé.docx"),
                                      QStringLiteral("resume")));
    check("soren finds Søren", hits(QStringLiteral("Søren.txt"),
                                    QStringLiteral("soren")));
    check("strasse finds Straße", hits(QStringLiteral("Straße.txt"),
                                       QStringLiteral("strasse")));
    check("no false hit", !hits(QStringLiteral("Tea.pdf"),
                                QStringLiteral("cafe")));
    check("missing token no hit", !hits(QStringLiteral("Report 2026.pdf"),
                                        QStringLiteral("report 2027")));
    check("combining-only query hits nothing",
          !hits(QStringLiteral("Café.pdf"), QStringLiteral("\u0301")));
    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
