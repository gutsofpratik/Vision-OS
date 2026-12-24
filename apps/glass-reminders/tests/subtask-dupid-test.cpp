// Backend harness (batch373): stored duplicate subtask ids within
// one reminder. subtaskIndex() returns the first match, so every
// later copy sharing an id is shadowed: toggle/rename/remove aimed
// at the clicked second subtask hit the first instead. Load must
// re-id later duplicates (first keeps its id; ids are scoped per
// parent, so the same id under another reminder is fine).
// Run via tests/run-subtask-dupid-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QVariantMap rowFor(const QVariantList& rows, const QString& title) {
    for (const QVariant& v : rows)
        if (v.toMap().value("title").toString() == title) return v.toMap();
    return {};
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-subtask-dupid-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    {
        QFile f(dir + "/reminders.json");
        f.open(QIODevice::WriteOnly);
        f.write(QStringLiteral(
            "[{\"id\":\"p1\",\"title\":\"Parent\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":false,\"done\":false,"
            "\"listId\":\"\",\"created\":\"2026-01-01\",\"completedAt\":\"\","
            "\"subtasks\":["
            "{\"id\":\"dup\",\"title\":\"First\",\"done\":false,"
            "\"created\":\"\",\"completedAt\":\"\",\"due\":\"\",\"flagged\":false},"
            "{\"id\":\"dup\",\"title\":\"Second\",\"done\":false,"
            "\"created\":\"\",\"completedAt\":\"\",\"due\":\"\",\"flagged\":false},"
            "{\"id\":\"dup\",\"title\":\"Third\",\"done\":false,"
            "\"created\":\"\",\"completedAt\":\"\",\"due\":\"\",\"flagged\":false},"
            "{\"id\":\"solo\",\"title\":\"Solo\",\"done\":false,"
            "\"created\":\"\",\"completedAt\":\"\",\"due\":\"\",\"flagged\":false}]},"
            "{\"id\":\"p2\",\"title\":\"Other\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":false,\"done\":false,"
            "\"listId\":\"\",\"created\":\"2026-01-01\",\"completedAt\":\"\","
            "\"subtasks\":["
            "{\"id\":\"dup\",\"title\":\"OtherFirst\",\"done\":false,"
            "\"created\":\"\",\"completedAt\":\"\",\"due\":\"\",\"flagged\":false}]}]")
            .toUtf8());
    }
    RemindersBackend rem;
    const QVariantList subs = rem.subtasks("p1");
    check(subs.size() == 4, "all stored subtasks load");
    QSet<QString> ids;
    for (const QVariant& v : subs)
        ids.insert(v.toMap().value("id").toString());
    check(ids.size() == 4 && !ids.contains(QString()),
          "subtask ids unique and non-empty within the parent");
    check(rowFor(subs, "First").value("id").toString() == "dup",
          "first subtask keeps the stored id");
    check(rowFor(subs, "Solo").value("id").toString() == "solo",
          "unique subtask id untouched");
    check(rowFor(rem.subtasks("p2"), "OtherFirst")
                  .value("id").toString() == "dup",
          "same id under another parent is scoped, untouched");

    // The formerly shadowed second copy is now addressable alone.
    const QString secondId = rowFor(subs, "Second").value("id").toString();
    rem.toggleSubtask("p1", secondId);
    QVariantList after = rem.subtasks("p1");
    check(rowFor(after, "Second").value("done").toBool()
              && !rowFor(after, "First").value("done").toBool()
              && !rowFor(after, "Third").value("done").toBool(),
          "toggle hits the clicked duplicate only");
    rem.renameSubtask("p1", secondId, "Second renamed");
    after = rem.subtasks("p1");
    check(!rowFor(after, "Second renamed").isEmpty()
              && rowFor(after, "First").value("title").toString() == "First",
          "rename hits the clicked duplicate only");
    const QString thirdId = rowFor(after, "Third").value("id").toString();
    rem.removeSubtask("p1", thirdId);
    after = rem.subtasks("p1");
    check(after.size() == 3 && rowFor(after, "Third").isEmpty()
              && !rowFor(after, "First").isEmpty(),
          "remove deletes the clicked duplicate only");

    // Healed ids persist: reload sees the same unique ids.
    RemindersBackend rem2;
    const QVariantList reloaded = rem2.subtasks("p1");
    QSet<QString> reloadedIds;
    for (const QVariant& v : reloaded)
        reloadedIds.insert(v.toMap().value("id").toString());
    check(reloaded.size() == 3 && reloadedIds.size() == 3
              && rowFor(reloaded, "Second renamed")
                         .value("id").toString() == secondId,
          "healed ids persist across reload");

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
