// Backend batch1073: Reminders search matched the whole query as
// one substring of one field, case-insensitively only -- "cafe"
// never found "Café", "budget report" (title + notes) found
// nothing, a subtask-only match needed the verbatim phrase.
// Real RemindersBackend, temp XDG (runner sets it).
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool hasTitle(const QVariantList& rows, const QString& title) {
    for (const QVariant& v : rows)
        if (v.toMap().value("title").toString() == title) return true;
    return false;
}
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-search-test");
    RemindersBackend b;
    const QString home = b.lists().first().toMap().value("id").toString();
    const QString a = b.addItem(QStringLiteral("Café budget"), "", 0,
                                home, false,
                                QStringLiteral("Report for Zoë"));
    b.setItemExtras(a, "Never", "None",
                    QStringLiteral("São Paulo"), "finance", "");
    const QString c = b.addItem("Apply", "", 0, home, false, "");
    b.addSubtask(c, QStringLiteral("Résumé polish"));
    b.addItem("Plain errand", "", 0, home, false, "");

    const auto q = [&b](const QString& query) {
        return b.filtered("all", "", query);
    };
    check(hasTitle(q("cafe"), QStringLiteral("Café budget")),
          "cafe finds Café (diacritic fold)");
    check(hasTitle(q("zoe"), QStringLiteral("Café budget")),
          "zoe finds Zoë in notes");
    check(hasTitle(q("budget report"), QStringLiteral("Café budget")),
          "budget report matches title + notes");
    check(hasTitle(q("report cafe"), QStringLiteral("Café budget")),
          "tokens match in any order");
    check(hasTitle(q("sao paulo"), QStringLiteral("Café budget")),
          "sao paulo finds São Paulo location");
    check(hasTitle(q("resume"), "Apply"),
          "resume finds Résumé subtask, parent surfaces");
    check(hasTitle(q("polish resume"), "Apply"),
          "subtask tokens match in any order");
    check(hasTitle(q("finance cafe"), QStringLiteral("Café budget")),
          "tag + title tokens combine");
    check(!hasTitle(q("cafe missingtoken"),
                    QStringLiteral("Café budget")),
          "every token must match");
    check(hasTitle(q(QStringLiteral("Café")), QStringLiteral("Café budget")),
          "accented query still matches");
    check(q("").size() == 3, "empty query lists all open");
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
