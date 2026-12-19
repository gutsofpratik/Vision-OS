// Backend harness: per-subtask due dates + flags + drag reorder.
// Real JSON files in a temp XDG_DATA_HOME (runner sets it), real
// backend, no fakes: old-schema normalisation, smart-list
// surfacing, counts, invalid due rejection, repeat-occurrence
// shifting, reorderSubtask moves/refusals, persistence reload.
// Run via tests/run-subtask-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool containsTitle(const QVariantList& rows, const QString& title) {
    for (const QVariant& v : rows)
        if (v.toMap().value("title").toString() == title) return true;
    return false;
}
static QVariantMap rowFor(const QVariantList& rows, const QString& title) {
    for (const QVariant& v : rows)
        if (v.toMap().value("title").toString() == title) return v.toMap();
    return {};
}
static QString subTitles(RemindersBackend& rem, const QString& parentId) {
    QStringList titles;
    for (const QVariant& v : rem.subtasks(parentId))
        titles << v.toMap().value("title").toString();
    return titles.join(",");
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-subtask-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    const QString yesterday =
        QDate::currentDate().addDays(-1).toString(Qt::ISODate);

    // Old-schema file: subtask without due/flagged, one hand-edited
    // invalid due. Both normalise; nothing is invented.
    {
        QFile f(dir + "/reminders.json");
        f.open(QIODevice::WriteOnly);
        f.write(QStringLiteral(
            "[{\"id\":\"old1\",\"title\":\"Old parent\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":false,\"done\":false,"
            "\"listId\":\"\",\"created\":\"2026-01-01\",\"completedAt\":\"\","
            "\"subtasks\":["
            "{\"id\":\"s1\",\"title\":\"legacy\",\"done\":false,"
            "\"created\":\"\",\"completedAt\":\"\"},"
            "{\"id\":\"s2\",\"title\":\"bad due\",\"done\":false,"
            "\"created\":\"\",\"completedAt\":\"\",\"due\":\"next friday\","
            "\"flagged\":true}]}]").toUtf8());
    }
    RemindersBackend rem;
    QVariantList subs = rem.subtasks("old1");
    check(subs.size() == 2
              && subs.at(0).toMap().value("due").toString().isEmpty()
              && !subs.at(0).toMap().value("flagged").toBool(),
          "old-schema subtask gains empty due + unflagged");
    check(subs.at(1).toMap().value("due").toString().isEmpty()
              && subs.at(1).toMap().value("flagged").toBool(),
          "hand-edited invalid subtask due cleared, flag kept");
    check(containsTitle(rem.filtered("flagged", "", ""), "Old parent"),
          "open flagged subtask surfaces parent in Flagged");

    // Parent with no due/flag of its own; subtask drives smart lists.
    const QString pid = rem.addItem("Trip prep", "", 0, "", false, "");
    check(!pid.isEmpty(), "parent created");
    const QString sid = rem.addSubtask(pid, "Book train");
    check(!sid.isEmpty(), "subtask created");
    check(!containsTitle(rem.filtered("today", "", ""), "Trip prep")
              && !containsTitle(rem.filtered("scheduled", "", ""),
                                "Trip prep"),
          "no due anywhere: absent from Today/Scheduled");

    rem.setSubtaskDue(pid, sid, yesterday + " 09:00");
    subs = rem.subtasks(pid);
    check(subs.first().toMap().value("overdue").toBool()
              && subs.first().toMap().value("dueLabel").toString()
                     .startsWith("Overdue"),
          "past subtask due decorates overdue + label");
    check(containsTitle(rem.filtered("today", "", ""), "Trip prep")
              && containsTitle(rem.filtered("scheduled", "", ""),
                               "Trip prep")
              && containsTitle(rem.filtered("overdue", "", ""),
                               "Trip prep"),
          "overdue subtask surfaces parent in Today/Scheduled/Overdue");
    QVariantMap row = rowFor(rem.filtered("all", "", ""), "Trip prep");
    check(row.value("subtaskOverdue").toInt() == 1
              && row.value("subtaskNextDueLabel").toString()
                     .startsWith("Overdue"),
          "row decorations carry subtask overdue + next due label");
    check(rem.overdueCount() >= 1 && rem.todayCount() >= 1,
          "counts include subtask-driven parent");

    // Invalid due rejected with error, previous value kept.
    rem.setSubtaskDue(pid, sid, "tomorrow-ish");
    check(!rem.error().isEmpty()
              && rem.subtasks(pid).first().toMap().value("due").toString()
                     == yesterday + " 09:00",
          "invalid subtask due rejected, old value kept");

    // Flag toggle + completing the subtask removes it from surfacing.
    rem.toggleSubtaskFlag(pid, sid);
    check(containsTitle(rem.filtered("flagged", "", ""), "Trip prep"),
          "flagged subtask surfaces parent in Flagged");
    rem.toggleSubtask(pid, sid); // done
    check(!containsTitle(rem.filtered("today", "", ""), "Trip prep")
              && !containsTitle(rem.filtered("flagged", "", ""),
                                "Trip prep"),
          "completed subtask no longer surfaces parent");
    check(!rem.subtasks(pid).first().toMap().value("overdue").toBool(),
          "completed subtask is not overdue");
    rem.toggleSubtask(pid, sid); // reopen
    rem.setSubtaskDue(pid, sid, ""); // clear
    check(!containsTitle(rem.filtered("scheduled", "", ""), "Trip prep"),
          "clearing subtask due removes parent from Scheduled");

    // Repeating parent: next occurrence shifts subtask due by the
    // same cycles, keeps the flag, reopens the subtask.
    const QString rid = rem.addItem("Water plants", yesterday + " 23:59",
                                    0, "", false, "");
    rem.setItemExtras(rid, "Daily", "None", "", "", "");
    const QString rsid = rem.addSubtask(rid, "Balcony pots");
    rem.setSubtaskDue(rid, rsid, yesterday); // date-only
    rem.toggleSubtaskFlag(rid, rsid);
    rem.toggleDone(rid); // completes + spawns next occurrence
    QVariantMap spawn;
    for (const QVariant& v : rem.filtered("all", "", ""))
        if (v.toMap().value("title").toString() == "Water plants"
            && !v.toMap().value("done").toBool())
            spawn = v.toMap();
    check(!spawn.isEmpty(), "repeat spawned next occurrence");
    const QDate spawnDue =
        QDate::fromString(spawn.value("due").toString().left(10),
                          Qt::ISODate);
    const int shift = int(QDate::fromString(yesterday, Qt::ISODate)
                              .daysTo(spawnDue));
    QVariantList spawnSubs = rem.subtasks(spawn.value("id").toString());
    check(spawnSubs.size() == 1
              && !spawnSubs.first().toMap().value("done").toBool()
              && spawnSubs.first().toMap().value("flagged").toBool(),
          "spawned subtask reopened with flag kept");
    check(spawnSubs.first().toMap().value("due").toString()
              == QDate::fromString(yesterday, Qt::ISODate)
                     .addDays(shift).toString(Qt::ISODate),
          "spawned subtask due shifted by same cycles, still date-only");

    // Drag reorder (reorderSubtask): before/after a target, empty
    // target = start/end, self/current-slot no-ops, unknown ids
    // refused with the order untouched, due/flag travel.
    const QString oid = rem.addItem("Packing", "", 0, "", false, "");
    const QString sa = rem.addSubtask(oid, "a");
    const QString sb = rem.addSubtask(oid, "b");
    const QString sc = rem.addSubtask(oid, "c");
    const QString sd = rem.addSubtask(oid, "d");
    rem.toggleSubtaskFlag(oid, sc);
    rem.setSubtaskDue(oid, sc, today);
    check(rem.reorderSubtask(oid, sa, sc, true)
              && subTitles(rem, oid) == "b,c,a,d",
          "drag subtask after a later target");
    check(rem.reorderSubtask(oid, sd, sb, false)
              && subTitles(rem, oid) == "d,b,c,a",
          "drag subtask before an earlier target");
    check(rem.reorderSubtask(oid, sa, "", false)
              && subTitles(rem, oid) == "a,d,b,c",
          "empty target, placeAfter=false: to the start");
    check(rem.reorderSubtask(oid, sa, "", true)
              && subTitles(rem, oid) == "d,b,c,a",
          "empty target, placeAfter=true: to the end");
    check(rem.reorderSubtask(oid, sb, sb, true)
              && rem.reorderSubtask(oid, sb, sc, false)
              && subTitles(rem, oid) == "d,b,c,a",
          "drop onto itself / current slot is a no-op success");
    check(!rem.reorderSubtask(oid, "nope", sb, false)
              && !rem.error().isEmpty()
              && !rem.reorderSubtask(oid, sb, "nope", false)
              && !rem.reorderSubtask("nope", sb, sc, false)
              && subTitles(rem, oid) == "d,b,c,a",
          "unknown parent/subtask/target refused, order untouched");
    const QVariantMap crow = rowFor(rem.subtasks(oid), "c");
    check(crow.value("flagged").toBool()
              && crow.value("due").toString() == today,
          "due/flag travel with the reordered subtask");

    // Persistence: a fresh backend over the same files sees it all.
    RemindersBackend rem2;
    check(containsTitle(rem2.filtered("flagged", "", ""), "Water plants")
              && rem2.subtasks(spawn.value("id").toString()).size() == 1,
          "subtask due/flag survive reload from disk");
    check(subTitles(rem2, oid) == "d,b,c,a",
          "subtask drag order survives reload from disk");
    (void)today;
    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
