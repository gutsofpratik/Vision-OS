// Harness for src/worldclock.*: abbreviation/DST state and
// the next clock change at fixed instants (real tz database),
// fixed-offset zones reporting no change, day/diff labels.
#include "worldclock.h"
#include <QCoreApplication>
#include <QTimeZone>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static QDateTime utc(int y, int mo, int d, int h = 12) {
    return QDateTime(QDate(y, mo, d), QTime(h, 0), QTimeZone::utc());
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QDateTime kolkata =
        utc(2026, 1, 15).toTimeZone(QTimeZone("Asia/Kolkata"));

    // New York in winter: EST, no DST, springs forward in March.
    QVariantMap ny = WorldClock::row(
        QStringLiteral("America/New_York"), utc(2026, 1, 15),
        kolkata, true);
    check(ny.value("city").toString() == "New York"
              && ny.value("time").toString() == "07:00"
              && ny.value("offset").toString() == "-05:00"
              && ny.value("abbrev").toString() == "EST"
              && !ny.value("dst").toBool()
              && ny.value("nextChange").toString()
                     == QStringLiteral(
                            "Clocks go forward 1h · Sun 8 Mar")
              && ny.value("day").toString() == "Today"
              && ny.value("diff").toString()
                     == "10h 30m behind you",
          "worldclock NY winter EST + spring-forward date");
    // New York in summer: EDT, DST, falls back in November.
    ny = WorldClock::row(QStringLiteral("America/New_York"),
                         utc(2026, 7, 15), kolkata, true);
    check(ny.value("abbrev").toString() == "EDT"
              && ny.value("dst").toBool()
              && ny.value("offset").toString() == "-04:00"
              && ny.value("nextChange").toString()
                     == QStringLiteral(
                            "Clocks go back 1h · Sun 1 Nov"),
          "worldclock NY summer EDT + fall-back date");
    // December: next change is next year, and says so.
    ny = WorldClock::row(QStringLiteral("America/New_York"),
                         utc(2026, 12, 15), kolkata, true);
    check(ny.value("nextChange").toString().endsWith("2027"),
          "worldclock next change names the year when it differs");
    // Fixed-offset zone: no DST, no invented clock change.
    const QVariantMap in = WorldClock::row(
        QStringLiteral("Asia/Kolkata"), utc(2026, 1, 15),
        kolkata, true);
    check(in.value("abbrev").toString() == "IST"
              && !in.value("dst").toBool()
              && in.value("nextChange").toString().isEmpty()
              && in.value("offset").toString() == "+05:30"
              && in.value("diff").toString() == "same time as you",
          "worldclock Kolkata fixed offset, no next change");
    const QVariantMap utcRow = WorldClock::row(
        QStringLiteral("UTC"), utc(2026, 1, 15), kolkata, false);
    check(utcRow.value("city").toString() == "UTC"
              && utcRow.value("nextChange").toString().isEmpty()
              && !utcRow.value("added").toBool(),
          "worldclock UTC row");
    // Southern hemisphere + half-hour DST step (Lord Howe).
    const QVariantMap lh = WorldClock::row(
        QStringLiteral("Australia/Lord_Howe"), utc(2026, 1, 15),
        kolkata, true);
    check(lh.value("dst").toBool()
              && lh.value("offset").toString() == "+11:00"
              && lh.value("nextChange").toString().contains(
                     QStringLiteral("go back 30m")),
          "worldclock Lord Howe half-hour DST step");
    // Day rollover east of the viewer.
    const QVariantMap ak = WorldClock::row(
        QStringLiteral("Pacific/Auckland"), utc(2026, 1, 15),
        kolkata, true);
    check(ak.value("day").toString() == "Tomorrow"
              && ak.value("dst").toBool(),
          "worldclock Auckland tomorrow + DST");
    // Zone splitting keeps multi-part regions.
    QString city, region;
    WorldClock::splitZone(
        QStringLiteral("America/Argentina/Buenos_Aires"),
        city, region);
    check(city == "Buenos Aires" && region == "Argentina",
          "worldclock splitZone multi-part id");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
