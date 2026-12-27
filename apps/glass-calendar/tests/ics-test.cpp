// Backend harness: .ics export/import round-trip. Recurring (with
// EXDATE), multi-day and timed events export to a real file, the
// export never overwrites, deleting everything and importing the
// file restores it, re-importing is all duplicates, and a foreign
// file's override attaches to its series while broken components
// are counted. Data lands in the throwaway XDG_DATA_HOME the
// runner sets. Run via tests/run-ics-test.sh.
#include "backend.h"
#include "icalendar.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTimeZone>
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

    // batch321 icslink: planted DANGLING symlinks at the export
    // name and its " 2" successor occupy those names. NewOnly
    // rightly refuses to write through them, but exists()
    // follows the link and reads them as free, so the export
    // used to fail outright instead of taking the next name.
    const QString outside1 = dir + "/outside1.ics";
    const QString outside2 = dir + "/outside2.ics";
    check(QFile::link(outside1, dir + "/link.ics")
              && QFile::link(outside2, dir + "/link 2.ics"),
          "batch321 dangling export-name symlinks planted");
    const QVariantMap expLink = b.exportIcs(dir + "/link.ics").toMap();
    check(expLink.value(QStringLiteral("ok")).toBool()
              && expLink.value(QStringLiteral("path")).toString()
                     == dir + "/link 3.ics"
              && readAll(dir + "/link 3.ics").contains(
                     QStringLiteral("BEGIN:VCALENDAR")),
          "batch321 export skips dangling symlinks to next name: "
              + expLink.value(QStringLiteral("error")).toString());
    check(!QFileInfo::exists(outside1)
              && !QFileInfo::exists(outside2)
              && QFileInfo(dir + "/link.ics").isSymLink()
              && QFileInfo(dir + "/link 2.ics").isSymLink(),
          "batch321 link targets never created, links untouched");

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

    // Time zones: a TZID event is an instant shown in local time,
    // its zone name round-trips on export, a Windows zone name
    // (Outlook) resolves, and an unknown zone keeps wall time.
    QFile zoned(dir + "/zoned.ics");
    check(zoned.open(QIODevice::WriteOnly), "zoned fixture writable");
    zoned.write(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Other//EN\r\n"
        "BEGIN:VEVENT\r\nUID:ny@other\r\n"
        "DTSTAMP:20261219T000000Z\r\n"
        "DTSTART;TZID=America/New_York:20260701T090000\r\n"
        "DTEND;TZID=America/New_York:20260701T100000\r\n"
        "SUMMARY:NY call\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:win@other\r\n"
        "DTSTAMP:20261219T000000Z\r\n"
        "DTSTART;TZID=Eastern Standard Time:20260701T090000\r\n"
        "DTEND;TZID=Eastern Standard Time:20260701T100000\r\n"
        "SUMMARY:Outlook call\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:odd@other\r\n"
        "DTSTAMP:20261219T000000Z\r\n"
        "DTSTART;TZID=Customized Time Zone:20260701T090000\r\n"
        "DTEND;TZID=Customized Time Zone:20260701T100000\r\n"
        "SUMMARY:Odd zone\r\nEND:VEVENT\r\n"
        "END:VCALENDAR\r\n");
    zoned.close();
    const QVariantMap zimp = b.importIcs(dir + "/zoned.ics").toMap();
    check(zimp.value(QStringLiteral("added")).toInt() == 3,
          "zoned import adds all three: "
              + zimp.value(QStringLiteral("error")).toString());
    const QDateTime nyLocal = QDateTime(QDate(2026, 7, 1), QTime(9, 0),
        QTimeZone("America/New_York")).toLocalTime();
    bool nyOk = false, winOk = false, oddOk = false;
    for (const QVariant& v : b.events()) {
        const QVariantMap m = v.toMap();
        const QString title = m.value(QStringLiteral("title")).toString();
        if (title == QStringLiteral("NY call"))
            nyOk = m.value(QStringLiteral("date")).toString()
                       == nyLocal.date().toString(Qt::ISODate)
                && m.value(QStringLiteral("time")).toString()
                       == nyLocal.time().toString(QStringLiteral("HH:mm"))
                && m.value(QStringLiteral("tzid")).toString()
                       == QStringLiteral("America/New_York");
        if (title == QStringLiteral("Outlook call"))
            winOk = m.value(QStringLiteral("date")).toString()
                        == nyLocal.date().toString(Qt::ISODate)
                 && m.value(QStringLiteral("time")).toString()
                        == nyLocal.time().toString(QStringLiteral("HH:mm"));
        if (title == QStringLiteral("Odd zone"))
            oddOk = m.value(QStringLiteral("date")).toString()
                        == QStringLiteral("2026-07-01")
                 && m.value(QStringLiteral("time")).toString()
                        == QStringLiteral("09:00")
                 && m.value(QStringLiteral("tzid")).toString()
                        == QStringLiteral("Customized Time Zone");
    }
    check(nyOk, "TZID event shown at the local instant, zone kept");
    check(winOk, "Windows zone name resolves to the same instant");
    check(oddOk, "unknown zone keeps wall time and name verbatim");
    const QVariantMap zexp = b.exportIcs(dir + "/zoned-out.ics").toMap();
    const QString zbody = readAll(
        zexp.value(QStringLiteral("path")).toString());
    check(zbody.contains(QStringLiteral(
              "DTSTART;TZID=America/New_York:20260701T090000"))
              && zbody.contains(QStringLiteral(
              "DTSTART;TZID=Eastern Standard Time:20260701T090000"))
              && zbody.contains(QStringLiteral(
              "DTSTART;TZID=Customized Time Zone:20260701T090000")),
          "export round-trips each zone's original wall time");

    // Batch753: an ordinal BYDAY in a YEARLY rule with no BYMONTH
    // counts within the YEAR (RFC 5545: BYDAY=20MO is the 20th
    // Monday of the year), not within each month. The old
    // expansion ran the monthly ordinal in all 12 months, so
    // 20MO never occurred again after DTSTART, 2TU fired on the
    // 2nd Tuesday of every month, and -1FR on every month's last
    // Friday. With BYMONTH the ordinal stays month-scoped, and
    // MONTHLY ordinals are unchanged.
    check(!b.addEventEx(QStringLiteral("YearMon"),
                        QStringLiteral("2026-05-18"), QString(), QString(),
                        QString(), QString(), QString(),
                        QStringLiteral("FREQ=YEARLY;BYDAY=20MO;COUNT=3"),
                        {}, QString()).isEmpty(),
          "yearly 20MO event created");
    check(countOn(b, "2026-05-18", "YearMon") == 1
              && countOn(b, "2027-05-17", "YearMon") == 1
              && countOn(b, "2028-05-15", "YearMon") == 1
              && countOn(b, "2029-05-14", "YearMon") == 0,
          "YEARLY BYDAY=20MO is the 20th Monday of each year");
    check(!b.addEventEx(QStringLiteral("YearTue"),
                        QStringLiteral("2026-01-13"), QString(), QString(),
                        QString(), QString(), QString(),
                        QStringLiteral("FREQ=YEARLY;BYDAY=2TU;COUNT=2"),
                        {}, QString()).isEmpty(),
          "yearly 2TU event created");
    check(countOn(b, "2026-01-13", "YearTue") == 1
              && countOn(b, "2026-02-10", "YearTue") == 0
              && countOn(b, "2027-01-12", "YearTue") == 1,
          "YEARLY BYDAY=2TU fires once a year, not monthly");
    check(!b.addEventEx(QStringLiteral("YearFri"),
                        QStringLiteral("2026-12-25"), QString(), QString(),
                        QString(), QString(), QString(),
                        QStringLiteral("FREQ=YEARLY;BYDAY=-1FR;COUNT=2"),
                        {}, QString()).isEmpty(),
          "yearly -1FR event created");
    check(countOn(b, "2026-12-25", "YearFri") == 1
              && countOn(b, "2027-01-29", "YearFri") == 0
              && countOn(b, "2027-12-31", "YearFri") == 1,
          "YEARLY BYDAY=-1FR is the last Friday of the year");
    check(!b.addEventEx(QStringLiteral("JuneSun"),
                        QStringLiteral("2026-06-07"), QString(), QString(),
                        QString(), QString(), QString(),
                        QStringLiteral(
                            "FREQ=YEARLY;BYMONTH=6;BYDAY=1SU;COUNT=2"),
                        {}, QString()).isEmpty(),
          "yearly BYMONTH ordinal event created");
    check(countOn(b, "2026-06-07", "JuneSun") == 1
              && countOn(b, "2026-07-05", "JuneSun") == 0
              && countOn(b, "2027-06-06", "JuneSun") == 1,
          "YEARLY BYMONTH=6 BYDAY=1SU stays month-scoped");
    check(!b.addEventEx(QStringLiteral("MonthTue"),
                        QStringLiteral("2026-01-13"), QString(), QString(),
                        QString(), QString(), QString(),
                        QStringLiteral("FREQ=MONTHLY;BYDAY=2TU;COUNT=3"),
                        {}, QString()).isEmpty(),
          "monthly 2TU event created");
    check(countOn(b, "2026-02-10", "MonthTue") == 1
              && countOn(b, "2026-03-10", "MonthTue") == 1,
          "MONTHLY BYDAY=2TU still fires monthly");
    check(b.describeRecurrence(
              QStringLiteral("FREQ=YEARLY;BYDAY=20MO"),
              QStringLiteral("2026-05-18"))
              .contains(QStringLiteral("20th Monday")),
          "yearly ordinal description names the year ordinal: "
              + b.describeRecurrence(
                    QStringLiteral("FREQ=YEARLY;BYDAY=20MO"),
                    QStringLiteral("2026-05-18")));

    const QVariantMap missing = b.importIcs(dir + "/nope.ics").toMap();
    check(!missing.value(QStringLiteral("ok")).toBool()
              && !missing.value(QStringLiteral("error")).toString().isEmpty(),
          "missing import file is a named error");


    // batch1148 (extra1148): unmanaged properties whose quoted
    // parameter values contain ':' or ';' (ALTREP="cid:..",
    // CN="Doe; Jo") must survive import -> store -> export.
    // componentToMap rebuilt extraProps lines with param values
    // unquoted, so mapToComponent split at the colon inside
    // ALTREP and at the semicolon inside CN, corrupting both.
    {
        QFile quoted(dir + "/quoted.ics");
        check(quoted.open(QIODevice::WriteOnly),
              "batch1148 quoted fixture writable");
        quoted.write(
            "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n"
            "PRODID:-//Other//EN\r\n"
            "BEGIN:VEVENT\r\nUID:quoted@other\r\n"
            "DTSTAMP:20261219T000000Z\r\n"
            "DTSTART:20270106T100000\r\n"
            "DTEND:20270106T110000\r\nSUMMARY:Quoted params\r\n"
            "X-CUSTOM;ALTREP=\"cid:p1@x\";CN=\"Doe; Jo\":hello\r\n"
            "END:VEVENT\r\nEND:VCALENDAR\r\n");
        quoted.close();
        const QVariantMap qimp =
            b.importIcs(dir + "/quoted.ics").toMap();
        check(qimp.value(QStringLiteral("added")).toInt() == 1,
              "batch1148 quoted-param event imported: "
                  + qimp.value(QStringLiteral("error")).toString());
        const QVariantMap qexp =
            b.exportIcs(dir + "/quoted-out.ics").toMap();
        check(qexp.value(QStringLiteral("ok")).toBool(),
              "batch1148 quoted-param export ok");
        const QString qbody = readAll(
            qexp.value(QStringLiteral("path")).toString());
        check(qbody.contains(QStringLiteral(
                  "X-CUSTOM;ALTREP=\"cid:p1@x\";CN=\"Doe; Jo\":hello")),
              "batch1148 quoted params survive round-trip: " + qbody);
    }

    // batch613: date-time values parse exactly or not at all --
    // an offset suffix is an instant (not floating local), a
    // VALUE mismatch never drops the time into an all-day event,
    // and trailing junk is invalid, never prefix-parsed.
    {
        const auto dt = [](const QString& v,
                           QMap<QString, QString> params = {}) {
            ICal::Property prop;
            prop.name = QStringLiteral("DTSTART");
            prop.value = v;
            prop.params = params;
            return ICal::parseDateTime(prop);
        };
        check(dt(QStringLiteral("20261225")).valid
                  && dt(QStringLiteral("20261225")).isDate,
              "batch613 plain date still valid");
        check(dt(QStringLiteral("20261225T090000")).time
                  == QTime(9, 0),
              "batch613 floating still valid");
        check(!dt(QStringLiteral("20261225T090000GARBAGE")).valid,
              "batch613 trailing junk invalid");
        check(!dt(QStringLiteral("20261225T090000Zjunk")).valid,
              "batch613 Z plus junk invalid");
        const auto off = dt(QStringLiteral("20261225T090000+0530"));
        check(off.valid && off.tzid == QStringLiteral("UTC")
                  && QDateTime(off.date, off.time, Qt::LocalTime)
                             .toUTC()
                         == QDateTime(QDate(2026, 12, 25),
                                      QTime(3, 30), Qt::UTC),
              "batch613 +0530 offset is the UTC instant");
        const auto off2 = dt(QStringLiteral("20261225T090000-05:00"));
        check(off2.valid
                  && QDateTime(off2.date, off2.time, Qt::LocalTime)
                             .toUTC()
                         == QDateTime(QDate(2026, 12, 25),
                                      QTime(14, 0), Qt::UTC),
              "batch613 -05:00 offset is the UTC instant");
        check(!dt(QStringLiteral("20261225T090000+2460")).valid
                  && !dt(QStringLiteral("20261225T090000+05")).valid,
              "batch613 impossible/short offset invalid");
        check(!dt(QStringLiteral("20261225T090000Z"),
                  {{QStringLiteral("VALUE"),
                    QStringLiteral("DATE")}})
                   .valid,
              "batch613 VALUE=DATE with date-time invalid");
        check(!dt(QStringLiteral("20261225"),
                  {{QStringLiteral("VALUE"),
                    QStringLiteral("DATE-TIME")}})
                   .valid,
              "batch613 VALUE=DATE-TIME with date invalid");
        check(!dt(QStringLiteral("20261225T090000Z"),
                  {{QStringLiteral("TZID"),
                    QStringLiteral("America/New_York")}})
                   .valid,
              "batch613 Z plus TZID invalid");
    }

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
