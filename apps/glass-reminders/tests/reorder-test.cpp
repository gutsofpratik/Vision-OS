// Backend harness: manual drag reorder (sortOrder). Real JSON files
// in a temp XDG_DATA_HOME (runner sets it), real backend, no fakes:
// old-file seeding from stored order, append-on-create, move
// before/after/ends, no-ops, unknown ids, filtered-view neighbour
// moves leaving hidden rows' relative order alone, subtasks/counts
// untouched, repeat-spawn slot, duplicate-sortOrder repair, and
// persistence across a reload. Run via tests/run-reorder-test.sh.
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
static QStringList titles(const QVariantList& rows) {
    QStringList out;
    for (const QVariant& v : rows)
        out << v.toMap().value("title").toString();
    return out;
}
static bool uniqueOrders(const QVariantList& rows) {
    QSet<int> seen;
    for (const QVariant& v : rows) {
        const QVariant so = v.toMap().value("sortOrder");
        if (!so.isValid() || seen.contains(so.toInt())) return false;
        seen.insert(so.toInt());
    }
    return true;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-reorder-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString today = QDate::currentDate().toString(Qt::ISODate);

    // Pre-sortOrder file in a stored order that due-date sorting
    // would NOT produce: seeding must keep exactly this order.
    {
        QFile f(dir + "/reminders.json");
        f.open(QIODevice::WriteOnly);
        f.write(QStringLiteral(
            "[{\"id\":\"a\",\"title\":\"Alpha\",\"notes\":\"\","
            "\"due\":\"2099-01-01\",\"priority\":0,\"flagged\":true,"
            "\"done\":false,\"listId\":\"\",\"created\":\"2026-01-01\","
            "\"completedAt\":\"\",\"subtasks\":[]},"
            "{\"id\":\"b\",\"title\":\"Bravo\",\"notes\":\"\","
            "\"due\":\"2020-01-01\",\"priority\":3,\"flagged\":false,"
            "\"done\":false,\"listId\":\"\",\"created\":\"2026-01-02\","
            "\"completedAt\":\"\",\"subtasks\":[]},"
            "{\"id\":\"c\",\"title\":\"Charlie\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":true,"
            "\"done\":false,\"listId\":\"\",\"created\":\"2026-01-03\","
            "\"completedAt\":\"\",\"subtasks\":[]},"
            "{\"id\":\"d\",\"title\":\"Delta\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":false,"
            "\"done\":false,\"listId\":\"\",\"created\":\"2026-01-04\","
            "\"completedAt\":\"\",\"subtasks\":[]}]").toUtf8());
    }
    RemindersBackend rem;
    check(titles(rem.filtered("all", "", ""))
              == QStringList{"Alpha", "Bravo", "Charlie", "Delta"},
          "old file seeded in stored order, not due order");
    check(uniqueOrders(rem.items()), "seeded sortOrders unique");

    // An unrelated edit (persist) must not re-sort by due.
    rem.toggleFlag("b");
    rem.toggleFlag("b");
    check(titles(rem.filtered("all", "", ""))
              == QStringList{"Alpha", "Bravo", "Charlie", "Delta"},
          "persist no longer due-sorts over manual order");

    // New reminders append at the end.
    const QString echo = rem.addItem("Echo", "", 0, "", false, "");
    check(!echo.isEmpty()
              && titles(rem.filtered("all", "", "")).last() == "Echo",
          "new reminder appends at end of manual order");

    // Move before / after / to the ends.
    check(rem.reorderItem("d", "a", false)
              && titles(rem.filtered("all", "", ""))
                     == QStringList{"Delta", "Alpha", "Bravo",
                                    "Charlie", "Echo"},
          "move before first visible neighbour");
    check(rem.reorderItem("d", echo, true)
              && titles(rem.filtered("all", "", ""))
                     == QStringList{"Alpha", "Bravo", "Charlie",
                                    "Echo", "Delta"},
          "move after last visible neighbour");
    check(rem.reorderItem("c", "", false)
              && titles(rem.filtered("all", "", "")).first()
                     == "Charlie",
          "empty target + before = very start");
    check(rem.reorderItem("c", "", true)
              && titles(rem.filtered("all", "", "")).last()
                     == "Charlie",
          "empty target + after = very end");
    check(uniqueOrders(rem.items()), "sortOrders renumbered unique");

    // No-ops and refusals leave the order untouched.
    const QStringList before = titles(rem.filtered("all", "", ""));
    check(rem.reorderItem("a", "a", true)
              && titles(rem.filtered("all", "", "")) == before,
          "drop onto itself is a successful no-op");
    check(rem.reorderItem("a", "b", false)
              && titles(rem.filtered("all", "", "")) == before,
          "already in that slot is a successful no-op");
    check(!rem.reorderItem("nope", "a", false)
              && !rem.error().isEmpty()
              && titles(rem.filtered("all", "", "")) == before,
          "unknown id refused with error, order kept");
    check(!rem.reorderItem("a", "nope", true)
              && titles(rem.filtered("all", "", "")) == before,
          "unknown target refused, order kept");

    // Filtered-view move: Flagged shows Alpha, Charlie (Bravo,
    // Delta, Echo hidden). Dragging Charlie before Alpha must not
    // disturb the hidden rows' relative order.
    check(titles(rem.filtered("flagged", "", ""))
              == QStringList{"Alpha", "Charlie"},
          "flagged view before filtered drag");
    check(rem.reorderItem("c", "a", false)
              && titles(rem.filtered("all", "", ""))
                     == QStringList{"Charlie", "Alpha", "Bravo",
                                    "Echo", "Delta"},
          "filtered drag slots next to visible neighbour, "
          "hidden relative order kept");

    // Subtasks and counts survive a reorder of their parent.
    const QString sub = rem.addSubtask("a", "Alpha step");
    const int allBefore = rem.allCount();
    const int flaggedBefore = rem.flaggedCount();
    check(!sub.isEmpty() && rem.reorderItem("a", "d", true)
              && rem.subtasks("a").size() == 1
              && rem.allCount() == allBefore
              && rem.flaggedCount() == flaggedBefore,
          "reorder keeps subtasks and counts");

    // Completing does not sink a reminder in manual order.
    const QString listId = rem.lists().first().toMap()
                               .value("id").toString();
    const QStringList listBefore =
        titles(rem.filtered("list", listId, ""));
    rem.toggleDone("b");
    check(titles(rem.filtered("list", listId, "")) == listBefore,
          "completing keeps the manual slot");
    rem.toggleDone("b"); // reopen

    // A repeating reminder's next occurrence appends with its own
    // sortOrder instead of colliding with the completed instance.
    const QString rep = rem.addItem("Repeat me", today, 0, "",
                                    false, "");
    rem.setItemExtras(rep, "Daily", "None", "", "", "");
    rem.toggleDone(rep);
    check(uniqueOrders(rem.items())
              && titles(rem.filtered("all", "", "")).last()
                     == "Repeat me",
          "repeat spawn appends with unique sortOrder");

    // The order is really on disk and survives a reload.
    {
        QFile f(dir + "/reminders.json");
        f.open(QIODevice::ReadOnly);
        check(QString::fromUtf8(f.readAll()).contains("sortOrder"),
              "sortOrder persisted in reminders.json");
    }
    const QStringList finalOrder =
        titles(rem.filtered("list", listId, ""));
    RemindersBackend rem2;
    check(titles(rem2.filtered("list", listId, "")) == finalOrder
              && uniqueOrders(rem2.items()),
          "manual order survives reload from disk");

    // Hand-edited duplicate sortOrders are repaired, keeping the
    // stored row order.
    {
        QFile f(dir + "/reminders.json");
        f.open(QIODevice::WriteOnly);
        f.write(QStringLiteral(
            "[{\"id\":\"x\",\"title\":\"Xray\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":false,"
            "\"done\":false,\"listId\":\"\",\"created\":\"2026-01-01\","
            "\"completedAt\":\"\",\"sortOrder\":0,\"subtasks\":[]},"
            "{\"id\":\"y\",\"title\":\"Yankee\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":false,"
            "\"done\":false,\"listId\":\"\",\"created\":\"2026-01-02\","
            "\"completedAt\":\"\",\"sortOrder\":0,\"subtasks\":[]},"
            "{\"id\":\"z\",\"title\":\"Zulu\",\"notes\":\"\","
            "\"due\":\"\",\"priority\":0,\"flagged\":false,"
            "\"done\":false,\"listId\":\"\",\"created\":\"2026-01-03\","
            "\"completedAt\":\"\",\"sortOrder\":\"soon\","
            "\"subtasks\":[]}]").toUtf8());
    }
    RemindersBackend rem3;
    check(titles(rem3.filtered("all", "", ""))
                  == QStringList{"Xray", "Yankee", "Zulu"}
              && uniqueOrders(rem3.items()),
          "duplicate/invalid sortOrder repaired in stored order");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
