// Backend harness: custom smart lists. Real JSON files in a temp
// XDG_DATA_HOME (runner sets it), real backend, no fakes:
// validation, ALL-rule matching (flag/priority/tag/due/list),
// subtask surfacing, completed inclusion, list-delete rewriting,
// persistence + hand-edited-file normalisation.
// Run via tests/run-smartlist-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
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
static QVariantMap smartByName(RemindersBackend& b, const QString& name) {
    for (const QVariant& v : b.smartLists())
        if (v.toMap().value("name").toString() == name) return v.toMap();
    return {};
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-smartlist-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QDate today = QDate::currentDate();
    const auto day = [&today](int offset) {
        return today.addDays(offset).toString(Qt::ISODate);
    };

    QString urgentId, listB;
    {
        RemindersBackend b;
        const QString home = b.lists().first().toMap().value("id").toString();
        b.addList("Work", "#ff453a");
        for (const QVariant& v : b.lists())
            if (v.toMap().value("name").toString() == "Work")
                listB = v.toMap().value("id").toString();
        const QString a = b.addItem("Alpha", day(0), 3, listB, true, "");
        b.setItemExtras(a, "Never", "None", "", "work,urgent", "");
        const QString c = b.addItem("Beta", day(20), 1, home, false, "");
        b.setItemExtras(c, "Never", "None", "", "workshop", "");
        const QString d = b.addItem("Gamma", "", 2, home, false, "");
        const QString e = b.addItem("Delta", day(-1), 3, home, false, "");
        // Open flagged + due-today subtask surfaces Epsilon.
        const QString f = b.addItem("Epsilon", "", 0, home, false, "");
        const QString sub = b.addSubtask(f, "step");
        b.toggleSubtaskFlag(f, sub);
        b.setSubtaskDue(f, sub, day(0));

        // Validation.
        check(!b.createSmartList("", "#fff", {{"flaggedOnly", true}})
                   .value("ok").toBool(), "empty name rejected");
        check(!b.createSmartList("Today", "#fff", {{"flaggedOnly", true}})
                   .value("ok").toBool(), "built-in name rejected");
        check(!b.createSmartList("Empty", "#fff", {}).value("ok").toBool(),
              "no rules rejected");
        check(!b.createSmartList("DoneOnly", "#fff",
                                 {{"includeCompleted", true}})
                   .value("ok").toBool(),
              "includeCompleted alone is not a rule");
        check(!b.createSmartList("BadP", "#fff", {{"priorityMin", 9}})
                   .value("ok").toBool(), "bad priority rejected");
        check(!b.createSmartList("BadDue", "#fff", {{"dueMode", "soon"}})
                   .value("ok").toBool(), "bad due mode rejected");
        check(!b.createSmartList("BadList", "#fff", {{"listId", "nope"}})
                   .value("ok").toBool(), "unknown list rejected");
        check(!b.createSmartList("BadTag", "#fff", {{"tag", "two words"}})
                   .value("ok").toBool(), "two-word tag rejected");

        // Flagged + high priority + tag + due today, all must hold.
        QVariantMap r = b.createSmartList(
            "Urgent work", "#ff453a",
            {{"flaggedOnly", true}, {"priorityMin", 3},
             {"tag", "#work"}, {"dueMode", "today"}});
        check(r.value("ok").toBool(), "create smart list");
        urgentId = r.value("id").toString();
        check(!b.createSmartList("urgent WORK", "#fff",
                                 {{"flaggedOnly", true}})
                   .value("ok").toBool(),
              "duplicate name rejected");
        QVariantList rows = b.filtered("smart", urgentId, "");
        check(rows.size() == 1 && hasTitle(rows, "Alpha"),
              "ALL rules must match (tag token, not workshop)");
        check(smartByName(b, "Urgent work").value("count").toInt() == 1,
              "count agrees");
        check(b.describeSmartList(urgentId).contains("#work")
                  && b.describeSmartList(urgentId).contains("flagged"),
              "describe summarises rules");
        check(b.filtered("smart", "no-such-id", "").isEmpty(),
              "unknown smart id is an empty view");
        check(b.filtered("smart", urgentId, "alpha").size() == 1
                  && b.filtered("smart", urgentId, "beta").isEmpty(),
              "search narrows smart view");

        // Due modes + subtask surfacing.
        r = b.createSmartList("Due soon", "#fff", {{"dueMode", "week"}});
        rows = b.filtered("smart", r.value("id").toString(), "");
        check(hasTitle(rows, "Alpha") && hasTitle(rows, "Delta")
                  && hasTitle(rows, "Epsilon") && !hasTitle(rows, "Beta")
                  && !hasTitle(rows, "Gamma"),
              "week includes overdue/today/subtask-due, excludes +20d/none");
        r = b.createSmartList("No date", "#fff", {{"dueMode", "none"}});
        rows = b.filtered("smart", r.value("id").toString(), "");
        check(rows.size() == 1 && hasTitle(rows, "Gamma"),
              "no-date excludes subtask-dated parent");
        r = b.createSmartList("Flaggedish", "#fff", {{"flaggedOnly", true}});
        rows = b.filtered("smart", r.value("id").toString(), "");
        check(hasTitle(rows, "Alpha") && hasTitle(rows, "Epsilon")
                  && rows.size() == 2,
              "flagged subtask surfaces parent");

        // Completed: excluded by default, included on request.
        b.toggleDone(e);
        r = b.createSmartList("Overdue open", "#fff",
                              {{"dueMode", "overdue"}});
        check(!hasTitle(b.filtered("smart", r.value("id").toString(), ""),
                        "Delta"),
              "completed excluded by default");
        r = b.createSmartList("Overdue all", "#fff",
                              {{"dueMode", "overdue"},
                               {"includeCompleted", true}});
        check(hasTitle(b.filtered("smart", r.value("id").toString(), ""),
                       "Delta"),
              "includeCompleted shows completed");
        b.toggleDone(e);

        // List rule + deleting that list clears it / removes rule-less.
        r = b.createSmartList("In Work", "#fff", {{"listId", listB}});
        check(hasTitle(b.filtered("smart", r.value("id").toString(), ""),
                       "Alpha"),
              "list rule matches its list");
        b.removeList(listB);
        check(smartByName(b, "In Work").isEmpty(),
              "rule-less smart list removed with its list");
        check(!smartByName(b, "Urgent work").isEmpty(),
              "other smart lists survive list deletion");

        // Update + delete.
        r = b.updateSmartList(urgentId, "Urgent work", "#ff453a",
                              {{"priorityMin", 3}});
        rows = b.filtered("smart", urgentId, "");
        check(r.value("ok").toBool() && hasTitle(rows, "Alpha")
                  && hasTitle(rows, "Delta") && rows.size() == 2,
              "update widens rules");
        check(b.deleteSmartList(urgentId).value("ok").toBool()
                  && smartByName(b, "Urgent work").isEmpty()
                  && b.filtered("all", "", "").size() == 5,
              "delete smart list leaves reminders untouched");
        check(!b.deleteSmartList(urgentId).value("ok").toBool(),
              "delete unknown smart list errors");
        (void)d;
    }

    // Persistence + hand-edited normalisation.
    {
        RemindersBackend b;
        check(!smartByName(b, "Due soon").isEmpty(),
              "smart lists persist across reload");
        QFile f(dir + "/reminder-smartlists.json");
        QJsonArray arr = f.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
        f.close();
        const int before = arr.size();
        arr << QJsonObject{{"id", "hand-1"}, {"name", "No rules"}};
        arr << QJsonObject{{"id", "hand-2"}, {"name", "Ghost list"},
                           {"listId", "vanished"}};
        if (!arr.isEmpty()) arr << arr.first();
        QFile wf(dir + "/reminder-smartlists.json");
        if (wf.open(QIODevice::WriteOnly))
            wf.write(QJsonDocument(arr).toJson());
        wf.close();
        RemindersBackend b2;
        check(b2.smartLists().size() == before,
              "hand-edited invalid/duplicate smart lists dropped");
    }

    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
