// Backend harness: time-zone picker support. Events created in a
// named zone are entered as that zone's wall time, stored as the
// same instant in local wall time with the zone kept, and exported
// back in the zone's wall time. Spring-forward gap times are
// refused by name, fall-back repeats use (and label) the second
// occurrence, unknown/Windows zone names keep existing import
// semantics, and the legacy updateEvent preserves the zone.
// Data lands in the throwaway XDG_DATA_HOME the runner sets; the
// runner pins TZ (default Asia/Kolkata) so local conversions are
// deterministic, and the suite also passes under other zones.
// Run via tests/run-timezone-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QTimeZone>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QVariantMap byTitle(CalendarBackend& b, const QString& title) {
    for (const QVariant& v : b.events()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("title")).toString() == title)
            return m;
    }
    return {};
}
static QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
// Local stored form of a wall time in a zone.
static QDateTime localOf(const QDate& d, const QTime& t, const char* zone) {
    return QDateTime(d, t, QTimeZone(zone)).toLocalTime();
}
static bool storedIs(const QVariantMap& m, const QDateTime& local) {
    return m.value(QStringLiteral("date")).toString()
               == local.date().toString(Qt::ISODate)
        && m.value(QStringLiteral("time")).toString()
               == local.time().toString(QStringLiteral("HH:mm"));
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString dir = tmp.path();
    CalendarBackend b;

    // Picker list: real IANA zones + UTC, no tzdata plumbing.
    bool hasNy = false, hasKolkata = false, hasUtc = false, plumbing = false;
    for (const QVariant& v : b.timeZones()) {
        const QVariantMap row = v.toMap();
        const QString id = row.value(QStringLiteral("id")).toString();
        if (id == QStringLiteral("America/New_York"))
            hasNy = row.value(QStringLiteral("label")).toString()
                        .contains(QStringLiteral("New York"));
        if (id == QStringLiteral("Asia/Kolkata")) hasKolkata = true;
        if (id == QStringLiteral("UTC")) hasUtc = true;
        if (id.startsWith(QStringLiteral("Etc/"))
            || id.startsWith(QStringLiteral("posix/"))
            || id.startsWith(QStringLiteral("right/")))
            plumbing = true;
    }
    check(hasNy && hasKolkata && hasUtc && !plumbing,
          "picker lists IANA zones + UTC, hides tzdata plumbing");
    check(!b.localTimeZoneId().isEmpty()
              && b.timeZoneLabel(QString()).contains(
                     QStringLiteral("Local"))
              && b.timeZoneLabel(QStringLiteral("America/New_York"))
                     == QStringLiteral("America/New_York")
              && b.timeZoneLabel(QStringLiteral("Customized Time Zone"))
                     .contains(QStringLiteral("unrecognised")),
          "zone labels: local default, IANA id, unknown named");

    // New event in a foreign zone: entered 09:00 New York.
    const QString ny = b.addEventEx(
        QStringLiteral("NY call"), QStringLiteral("2026-07-01"),
        QStringLiteral("09:00"), QStringLiteral("10:00"),
        QString(), QString(), QStringLiteral("blue"), QString(), {},
        QString(), -1, QStringLiteral("America/New_York"));
    check(!ny.isEmpty(), "zoned event created: " + b.error());
    const QVariantMap nyMap = byTitle(b, QStringLiteral("NY call"));
    check(storedIs(nyMap, localOf(QDate(2026, 7, 1), QTime(9, 0),
                                  "America/New_York"))
              && nyMap.value(QStringLiteral("tzid")).toString()
                     == QStringLiteral("America/New_York"),
          "stored at the local instant, zone kept");

    // UTC and local-default events.
    check(!b.addEventEx(QStringLiteral("UTC call"),
                        QStringLiteral("2026-07-01"),
                        QStringLiteral("09:00"), QStringLiteral("10:00"),
                        QString(), QString(), QStringLiteral("blue"),
                        QString(), {}, QString(), -1,
                        QStringLiteral("UTC")).isEmpty()
              && storedIs(byTitle(b, QStringLiteral("UTC call")),
                          QDateTime(QDate(2026, 7, 1), QTime(9, 0),
                                    Qt::UTC).toLocalTime()),
          "UTC event stored at the local instant");
    check(!b.addEventEx(QStringLiteral("Local call"),
                        QStringLiteral("2026-07-01"),
                        QStringLiteral("09:00"), QStringLiteral("10:00"),
                        QString(), QString(), QStringLiteral("blue"),
                        QString(), {}, QString()).isEmpty()
              && byTitle(b, QStringLiteral("Local call"))
                         .value(QStringLiteral("tzid")).toString().isEmpty()
              && byTitle(b, QStringLiteral("Local call"))
                         .value(QStringLiteral("time")).toString()
                     == QStringLiteral("09:00"),
          "no zone picked = local wall time, floating");

    // Export preserves each zone's wall time.
    const QVariantMap exp = b.exportIcs(dir + "/zones.ics").toMap();
    const QString body = readAll(exp.value(QStringLiteral("path")).toString());
    check(body.contains(QStringLiteral(
              "DTSTART;TZID=America/New_York:20260701T090000"))
              && body.contains(QStringLiteral(
                     "DTEND;TZID=America/New_York:20260701T100000"))
              && body.contains(QStringLiteral("DTSTART:20260701T090000Z")),
          "export emits the picked zones' wall times (UTC as Z)");

    // DST gap refused, repeat labelled + second occurrence.
    check(b.wallTimeIssue(QStringLiteral("2026-03-08"),
                          QStringLiteral("02:30"),
                          QStringLiteral("America/New_York"))
              .contains(QStringLiteral("doesn't exist")),
          "spring-forward gap is named before saving");
    check(b.addEventEx(QStringLiteral("Gap"), QStringLiteral("2026-03-08"),
                       QStringLiteral("02:30"), QStringLiteral("03:30"),
                       QString(), QString(), QStringLiteral("blue"),
                       QString(), {}, QString(), -1,
                       QStringLiteral("America/New_York")).isEmpty()
              && b.error().contains(QStringLiteral("doesn't exist"))
              && byTitle(b, QStringLiteral("Gap")).isEmpty(),
          "gap start refused, nothing stored");
    check(b.wallTimeIssue(QStringLiteral("2026-11-01"),
                          QStringLiteral("01:30"),
                          QStringLiteral("America/New_York"))
              .contains(QStringLiteral("happens twice")),
          "fall-back repeat is labelled before saving");
    check(!b.addEventEx(QStringLiteral("Repeat"),
                        QStringLiteral("2026-11-01"),
                        QStringLiteral("01:30"), QStringLiteral("02:30"),
                        QString(), QString(), QStringLiteral("blue"),
                        QString(), {}, QString(), -1,
                        QStringLiteral("America/New_York")).isEmpty()
              && storedIs(byTitle(b, QStringLiteral("Repeat")),
                          QDateTime(QDate(2026, 11, 1), QTime(6, 30),
                                    Qt::UTC).toLocalTime()),
          "ambiguous time stored as its second occurrence (EST)");

    // Default end is a real hour across the spring jump.
    check(!b.addEventEx(QStringLiteral("Jump"),
                        QStringLiteral("2026-03-08"),
                        QStringLiteral("01:30"), QString(),
                        QString(), QString(), QStringLiteral("blue"),
                        QString(), {}, QString(), -1,
                        QStringLiteral("America/New_York")).isEmpty(),
          "event before the jump created with default end");
    const QVariantMap exp2 = b.exportIcs(dir + "/jump.ics").toMap();
    check(readAll(exp2.value(QStringLiteral("path")).toString())
              .contains(QStringLiteral(
                  "DTEND;TZID=America/New_York:20260308T033000")),
          "default end lands 03:30 EDT, not in the gap");

    // Conversion helper (editor open / picker change).
    const QVariantMap conv = b.convertWallTime(
        QStringLiteral("2026-07-01"), QStringLiteral("09:00"),
        QStringLiteral("America/New_York"), QString());
    const QDateTime nyLocal = localOf(QDate(2026, 7, 1), QTime(9, 0),
                                      "America/New_York");
    const QVariantMap back = b.convertWallTime(
        conv.value(QStringLiteral("date")).toString(),
        conv.value(QStringLiteral("time")).toString(), QString(),
        QStringLiteral("America/New_York"));
    check(conv.value(QStringLiteral("ok")).toBool()
              && conv.value(QStringLiteral("date")).toString()
                     == nyLocal.date().toString(Qt::ISODate)
              && back.value(QStringLiteral("date")).toString()
                     == QStringLiteral("2026-07-01")
              && back.value(QStringLiteral("time")).toString()
                     == QStringLiteral("09:00"),
          "convertWallTime round-trips zone <-> local");
    check(!b.convertWallTime(QStringLiteral("2026-07-01"),
                             QStringLiteral("09:00"),
                             QStringLiteral("Customized Time Zone"),
                             QString())
               .value(QStringLiteral("ok")).toBool()
              && !b.convertWallTime(QStringLiteral("2026-03-08"),
                                    QStringLiteral("02:30"),
                                    QStringLiteral("America/New_York"),
                                    QString())
                      .value(QStringLiteral("ok")).toBool(),
          "conversion refuses unknown zones and gap times by name");

    // Editing the zone: same instant entered as London wall time.
    const QDateTime london = QDateTime(QDate(2026, 7, 1), QTime(9, 0),
                                       QTimeZone("America/New_York"))
                                 .toTimeZone(QTimeZone("Europe/London"));
    check(b.updateEventEx(ny, QStringLiteral("NY call"),
                          london.date().toString(Qt::ISODate),
                          london.time().toString(QStringLiteral("HH:mm")),
                          london.addSecs(3600).time().toString(
                              QStringLiteral("HH:mm")),
                          QString(), QString(), QStringLiteral("blue"),
                          QString(), {}, QStringLiteral("series"),
                          QString(), QString(), -1,
                          QStringLiteral("Europe/London")),
          "zone edit saves: " + b.error());
    const QVariantMap moved = byTitle(b, QStringLiteral("NY call"));
    check(storedIs(moved, nyLocal)
              && moved.value(QStringLiteral("tzid")).toString()
                     == QStringLiteral("Europe/London"),
          "changing only the zone keeps the instant, updates tzid");

    // Legacy updateEvent (local fields) preserves the zone.
    check(b.updateEvent(ny, QStringLiteral("Renamed"),
                        moved.value(QStringLiteral("date")).toString(),
                        moved.value(QStringLiteral("time")).toString(),
                        moved.value(QStringLiteral("endTime")).toString(),
                        QString(), QString(), QStringLiteral("blue"))
              && byTitle(b, QStringLiteral("Renamed"))
                         .value(QStringLiteral("tzid")).toString()
                     == QStringLiteral("Europe/London")
              && storedIs(byTitle(b, QStringLiteral("Renamed")), nyLocal),
          "legacy updateEvent preserves zone and instant");

    // All-day carries no zone; unknown/Windows names keep import rules.
    check(!b.addEventEx(QStringLiteral("Holiday"),
                        QStringLiteral("2026-07-04"), QString(), QString(),
                        QString(), QString(), QStringLiteral("red"),
                        QString(), {}, QString(), -1,
                        QStringLiteral("America/New_York")).isEmpty()
              && byTitle(b, QStringLiteral("Holiday"))
                     .value(QStringLiteral("tzid")).toString().isEmpty(),
          "all-day event stores no zone");
    check(!b.addEventEx(QStringLiteral("Odd zone"),
                        QStringLiteral("2026-07-01"),
                        QStringLiteral("09:00"), QStringLiteral("10:00"),
                        QString(), QString(), QStringLiteral("blue"),
                        QString(), {}, QString(), -1,
                        QStringLiteral("Customized Time Zone")).isEmpty()
              && byTitle(b, QStringLiteral("Odd zone"))
                         .value(QStringLiteral("time")).toString()
                     == QStringLiteral("09:00"),
          "unknown zone keeps wall time verbatim");
    check(!b.addEventEx(QStringLiteral("Outlook call"),
                        QStringLiteral("2026-07-01"),
                        QStringLiteral("09:00"), QStringLiteral("10:00"),
                        QString(), QString(), QStringLiteral("blue"),
                        QString(), {}, QString(), -1,
                        QStringLiteral("Eastern Standard Time")).isEmpty()
              && storedIs(byTitle(b, QStringLiteral("Outlook call")),
                          nyLocal),
          "Windows zone name resolves like import does");

    // Multi-day zoned span + recurring zoned series with scopes.
    check(!b.addEventEx(QStringLiteral("Conference"),
                        QStringLiteral("2026-07-01"),
                        QStringLiteral("09:00"), QStringLiteral("17:00"),
                        QString(), QString(), QStringLiteral("teal"),
                        QString(), {}, QStringLiteral("2026-07-03"), -1,
                        QStringLiteral("America/New_York")).isEmpty(),
          "multi-day zoned event created");
    const QVariantMap exp3 = b.exportIcs(dir + "/conf.ics").toMap();
    check(readAll(exp3.value(QStringLiteral("path")).toString())
              .contains(QStringLiteral(
                  "DTEND;TZID=America/New_York:20260703T170000")),
          "multi-day end exports in the picked zone");
    const QString series = b.addEventEx(
        QStringLiteral("Weekly NY"), QStringLiteral("2026-07-06"),
        QStringLiteral("09:00"), QStringLiteral("09:30"),
        QString(), QString(), QStringLiteral("green"),
        QStringLiteral("FREQ=WEEKLY;COUNT=3"), {}, QString(), -1,
        QStringLiteral("America/New_York"));
    check(!series.isEmpty(), "recurring zoned series created");
    const QString occLocal = localOf(QDate(2026, 7, 13), QTime(9, 0),
                                     "America/New_York")
                                 .date().toString(Qt::ISODate);
    check(b.updateEventEx(series, QStringLiteral("Weekly NY (moved)"),
                          QStringLiteral("2026-07-13"),
                          QStringLiteral("11:00"), QStringLiteral("11:30"),
                          QString(), QString(), QStringLiteral("green"),
                          QStringLiteral("FREQ=WEEKLY;COUNT=3"), {},
                          QStringLiteral("occurrence"), occLocal,
                          QString(), -1,
                          QStringLiteral("America/New_York")),
          "occurrence edit in zone saves: " + b.error());
    const QVariantMap override = byTitle(
        b, QStringLiteral("Weekly NY (moved)"));
    check(override.value(QStringLiteral("tzid")).toString()
                  == QStringLiteral("America/New_York")
              && storedIs(override, localOf(QDate(2026, 7, 13),
                                            QTime(11, 0),
                                            "America/New_York")),
          "override keeps the zone and converted instant");
    const QString lastLocal = localOf(QDate(2026, 7, 20), QTime(9, 0),
                                      "America/New_York")
                                  .date().toString(Qt::ISODate);
    check(b.updateEventEx(series, QStringLiteral("Weekly NY"),
                          QStringLiteral("2026-07-20"),
                          QStringLiteral("09:00"), QStringLiteral("09:30"),
                          QString(), QString(), QStringLiteral("green"),
                          QStringLiteral("FREQ=WEEKLY;COUNT=3"), {},
                          QStringLiteral("following"), lastLocal,
                          QString(), -1,
                          QStringLiteral("America/New_York")),
          "following split in zone saves: " + b.error());
    int zonedSeries = 0;
    for (const QVariant& v : b.events()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("title")).toString()
                == QStringLiteral("Weekly NY")
            && m.value(QStringLiteral("tzid")).toString()
                   == QStringLiteral("America/New_York"))
            ++zonedSeries;
    }
    check(zonedSeries == 2,
          "split keeps the zone on both series halves");

    // Persistence: a fresh backend reads the zone back.
    CalendarBackend reloaded;
    check(byTitle(reloaded, QStringLiteral("Renamed"))
                  .value(QStringLiteral("tzid")).toString()
              == QStringLiteral("Europe/London"),
          "tzid persists across reload");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
