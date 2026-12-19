// Backend harness: .ics export/import round-trip. Recurring (with
// EXDATE), multi-day and timed events export to a real file, the
// export never overwrites, deleting everything and importing the
// file restores it, re-importing is all duplicates, and a foreign
// file's override attaches to its series while broken components
// are counted. Data lands in the throwaway XDG_DATA_HOME the
// runner sets. Run via tests/run-ics-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static int countOn(CalendarBackend& b, const QString& date,
                   const QString& title) {
    int n = 0;
    for (const QVariant& v : b.eventsOn(date))
        if (v.toMap().value(QStringLiteral("title")).toString() == title)
            ++n;
    return n;
}
static QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString dir = tmp.path();
    CalendarBackend b;

    const QString weekly = b.addEventEx(
        QStringLiteral("Standup"), QStringLiteral("2026-12-21"),
        QStringLiteral("09:00"), QStringLiteral("09:30"),
        QStringLiteral("Room 1"), QStringLiteral("Notes, with comma"),
        QStringLiteral("green"), QStringLiteral("FREQ=WEEKLY;COUNT=4"),
        {QStringLiteral("2026-12-28")}, QString());
    check(!weekly.isEmpty(), "recurring event created");
    check(!b.addEventEx(QStringLiteral("Trip"),
                        QStringLiteral("2026-12-24"), QString(), QString(),
                        QString(), QString(), QStringLiteral("orange"),
                        QString(), {}, QStringLiteral("2026-12-27"))
               .isEmpty(),
          "multi-day event created");

    const QVariantMap exp = b.exportIcs(dir + "/cal.ics").toMap();
    check(exp.value(QStringLiteral("ok")).toBool()
              && exp.value(QStringLiteral("count")).toInt() == 2
              && exp.value(QStringLiteral("path")).toString()
                     == dir + "/cal.ics",
          "export writes both events: "
              + exp.value(QStringLiteral("error")).toString());
    const QString body = readAll(dir + "/cal.ics");
    check(body.contains(QStringLiteral("BEGIN:VCALENDAR"))
              && body.contains(QStringLiteral("RRULE:FREQ=WEEKLY;COUNT=4"))
              && body.contains(QStringLiteral("EXDATE"))
              && body.contains(QStringLiteral("X-VISION-COLOR:green")),
          "export carries RRULE, EXDATE and colour");
    const QVariantMap exp2 = b.exportIcs(dir + "/cal.ics").toMap();
    check(exp2.value(QStringLiteral("ok")).toBool()
              && exp2.value(QStringLiteral("path")).toString()
                     == dir + "/cal 2.ics"
              && readAll(dir + "/cal.ics") == body,
          "second export takes the next name, never overwrites");

    // Wipe and restore from the file.
    QStringList ids;
    for (const QVariant& v : b.events())
        ids << v.toMap().value(QStringLiteral("id")).toString();
    for (const QString& id : ids) b.removeEvent(id);
    check(b.events().isEmpty(), "all events deleted before import");
    const QVariantMap imp = b.importIcs(dir + "/cal.ics").toMap();
    check(imp.value(QStringLiteral("ok")).toBool()
              && imp.value(QStringLiteral("added")).toInt() == 2
              && imp.value(QStringLiteral("duplicates")).toInt() == 0,
          "import restores both events: "
              + imp.value(QStringLiteral("error")).toString());
    check(countOn(b, "2026-12-21", "Standup") == 1
              && countOn(b, "2026-12-28", "Standup") == 0
              && countOn(b, "2027-01-04", "Standup") == 1,
          "recurrence + EXDATE survive the round-trip");
    check(countOn(b, "2026-12-26", "Trip") == 1,
          "multi-day span survives the round-trip");
    bool colourKept = false;
    for (const QVariant& v : b.events())
        if (v.toMap().value(QStringLiteral("title")).toString()
                == QStringLiteral("Standup"))
            colourKept = v.toMap().value(QStringLiteral("color")).toString()
                         == QStringLiteral("green");
    check(colourKept, "calendar colour survives the round-trip");

    const QVariantMap again = b.importIcs(dir + "/cal.ics").toMap();
    check(again.value(QStringLiteral("added")).toInt() == 0
              && again.value(QStringLiteral("duplicates")).toInt() == 2,
          "re-import is all duplicates, nothing doubled");

    // Foreign file: master + edited occurrence + broken component.
    QFile foreign(dir + "/foreign.ics");
    check(foreign.open(QIODevice::WriteOnly), "foreign fixture writable");
    foreign.write(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n"
        "PRODID:-//Other//EN\r\n"
        "BEGIN:VEVENT\r\nUID:foreign-1@other\r\n"
        "DTSTAMP:20261219T000000Z\r\nDTSTART:20270105T100000\r\n"
        "DTEND:20270105T110000\r\nSUMMARY:Gym\r\n"
        "RRULE:FREQ=WEEKLY;COUNT=3\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:foreign-1@other\r\n"
        "DTSTAMP:20261219T000000Z\r\n"
        "RECURRENCE-ID:20270112T100000\r\n"
        "DTSTART:20270112T120000\r\nDTEND:20270112T130000\r\n"
        "SUMMARY:Gym (moved)\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:broken@other\r\n"
        "SUMMARY:No date at all\r\nEND:VEVENT\r\n"
        "END:VCALENDAR\r\n");
    foreign.close();
    const QVariantMap fimp = b.importIcs(dir + "/foreign.ics").toMap();
    check(fimp.value(QStringLiteral("ok")).toBool()
              && fimp.value(QStringLiteral("added")).toInt() == 2
              && fimp.value(QStringLiteral("skipped")).toInt() >= 1,
          "foreign import adds master+override, counts the broken one");
    check(countOn(b, "2027-01-05", "Gym") == 1
              && countOn(b, "2027-01-12", "Gym") == 0
              && countOn(b, "2027-01-12", "Gym (moved)") == 1
              && countOn(b, "2027-01-19", "Gym") == 1,
          "imported override replaces its occurrence only");

    const QVariantMap missing = b.importIcs(dir + "/nope.ics").toMap();
    check(!missing.value(QStringLiteral("ok")).toBool()
              && !missing.value(QStringLiteral("error")).toString().isEmpty(),
          "missing import file is a named error");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
