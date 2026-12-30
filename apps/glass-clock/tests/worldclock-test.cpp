// Harness for src/worldclock.*: abbreviation/DST state and
// the next clock change at fixed instants (real tz database),
// fixed-offset zones reporting no change, day/diff labels,
// and meeting-time conversion across zones (day shifts, DST
// gap refusal, fall-back overlap note).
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


    // Meeting time: 17:00 in Kolkata stated in New York,
    // London and Auckland (next day there).
    auto meetingRow = [](const QVariantMap& result,
                         const QString& id) {
        for (const QVariant& v :
             result.value(QStringLiteral("rows")).toList()) {
            const QVariantMap row = v.toMap();
            if (row.value(QStringLiteral("id")).toString() == id)
                return row;
        }
        return QVariantMap();
    };
    const QStringList cities = {
        QStringLiteral("Asia/Kolkata"),
        QStringLiteral("America/New_York"),
        QStringLiteral("Europe/London"),
        QStringLiteral("Pacific/Auckland")};
    QVariantMap meet = WorldClock::meetingTimes(
        cities, QStringLiteral("Asia/Kolkata"),
        QDate(2026, 1, 15), QTime(17, 0));
    check(meet.value("ok").toBool()
              && meet.value("note").toString().isEmpty()
              && meetingRow(meet, "Asia/Kolkata")
                         .value("time").toString() == "17:00"
              && meetingRow(meet, "Asia/Kolkata")
                         .value("source").toBool()
              && meetingRow(meet, "America/New_York")
                         .value("time").toString() == "06:30"
              && meetingRow(meet, "America/New_York")
                         .value("abbrev").toString() == "EST"
              && meetingRow(meet, "America/New_York")
                         .value("dayLabel").toString() == "same day"
              && meetingRow(meet, "Europe/London")
                         .value("time").toString() == "11:30"
              && meetingRow(meet, "Pacific/Auckland")
                         .value("time").toString() == "00:30"
              && meetingRow(meet, "Pacific/Auckland")
                         .value("dayShift").toInt() == 1
              && meetingRow(meet, "Pacific/Auckland")
                         .value("dayLabel").toString() == "next day"
              && meetingRow(meet, "Pacific/Auckland")
                         .value("date").toString() == "Fri 16 Jan",
          "worldclock meeting Kolkata 17:00 across cities");
    // Summer source in New York (EDT): London is on BST.
    meet = WorldClock::meetingTimes(
        cities, QStringLiteral("America/New_York"),
        QDate(2026, 7, 15), QTime(9, 0));
    check(meet.value("ok").toBool()
              && meetingRow(meet, "Asia/Kolkata")
                         .value("time").toString() == "18:30"
              && meetingRow(meet, "Europe/London")
                         .value("time").toString() == "14:00"
              && meetingRow(meet, "Europe/London")
                         .value("abbrev").toString() == "BST"
              && meetingRow(meet, "Europe/London")
                         .value("dst").toBool(),
          "worldclock meeting New York summer EDT/BST");
    // Previous-day shift west of the source.
    meet = WorldClock::meetingTimes(
        cities, QStringLiteral("Pacific/Auckland"),
        QDate(2026, 1, 15), QTime(1, 0));
    check(meet.value("ok").toBool()
              && meetingRow(meet, "America/New_York")
                         .value("time").toString() == "07:00"
              && meetingRow(meet, "America/New_York")
                         .value("dayShift").toInt() == -1
              && meetingRow(meet, "America/New_York")
                         .value("dayLabel").toString()
                     == "previous day",
          "worldclock meeting previous-day shift");
    // Spring-forward gap: 02:30 never occurs in New York on
    // 8 Mar 2026 -- refused, not silently shifted to 03:30.
    meet = WorldClock::meetingTimes(
        cities, QStringLiteral("America/New_York"),
        QDate(2026, 3, 8), QTime(2, 30));
    check(!meet.value("ok").toBool()
              && meet.value("error").toString()
                     .contains(QStringLiteral("does not occur"))
              && meet.value("rows").toList().isEmpty(),
          "worldclock meeting DST gap refused");
    // Fall-back overlap: 01:30 occurs twice in New York on
    // 1 Nov 2026 -- first occurrence (EDT) converts, noted.
    meet = WorldClock::meetingTimes(
        cities, QStringLiteral("America/New_York"),
        QDate(2026, 11, 1), QTime(1, 30));
    check(meet.value("ok").toBool()
              && meet.value("note").toString()
                     .contains(QStringLiteral("occurs twice"))
              && meetingRow(meet, "Asia/Kolkata")
                         .value("time").toString() == "11:00",
          "worldclock meeting DST overlap first occurrence");
    // Half-hour step (batch623): Lord Howe falls back 30m on
    // 5 Apr 2026, so 01:45 occurs twice; the first (+11:00,
    // DST) converts, and the 02:15 spring gap on 4 Oct 2026
    // (02:00 -> 02:30) is refused.
    meet = WorldClock::meetingTimes(
        {QStringLiteral("Australia/Lord_Howe"),
         QStringLiteral("Asia/Kolkata")},
        QStringLiteral("Australia/Lord_Howe"),
        QDate(2026, 4, 5), QTime(1, 45));
    check(meet.value("ok").toBool()
              && meet.value("note").toString()
                     .contains(QStringLiteral("occurs twice"))
              && meetingRow(meet, "Australia/Lord_Howe")
                         .value("offset").toString() == "+11:00"
              && meetingRow(meet, "Australia/Lord_Howe")
                         .value("dst").toBool(),
          "worldclock meeting Lord Howe overlap first occurrence");
    check(!WorldClock::meetingTimes(
               cities, QStringLiteral("Australia/Lord_Howe"),
               QDate(2026, 10, 4), QTime(2, 15))
               .value("ok").toBool(),
          "worldclock meeting Lord Howe half-hour gap refused");
    // Whole skipped day (batch623): Samoa jumped the dateline
    // on 30 Dec 2011, so no wall time that day occurs in Apia.
    check(!WorldClock::meetingTimes(
               cities, QStringLiteral("Pacific/Apia"),
               QDate(2011, 12, 30), QTime(12, 0))
               .value("ok").toBool(),
          "worldclock meeting skipped day refused");
    // Duplicates/invalid ids dropped; junk inputs refused.
    meet = WorldClock::meetingTimes(
        {QStringLiteral("Asia/Kolkata"),
         QStringLiteral("Asia/Kolkata"),
         QStringLiteral("Nowhere/Special")},
        QStringLiteral("Asia/Kolkata"),
        QDate(2026, 1, 15), QTime(9, 0));
    check(meet.value("ok").toBool()
              && meet.value("rows").toList().size() == 1,
          "worldclock meeting dedupes and drops invalid zones");
    check(!WorldClock::meetingTimes(
               cities, QStringLiteral("Asia/Kolkata"),
               QDate(2026, 2, 30), QTime(9, 0))
               .value("ok").toBool()
              && !WorldClock::meetingTimes(
                      cities, QStringLiteral("Nowhere/Special"),
                      QDate(2026, 1, 15), QTime(9, 0))
                      .value("ok").toBool(),
          "worldclock meeting refuses impossible date/source");

    // Batch743: city search keys fold the spelling a person
    // actually types onto the ASCII tz-database spelling.
    // "São Paulo"/"Zürich"/"Bogotá" (composed or decomposed),
    // "N'Djamena", and hyphen/underscore separators must find
    // Sao_Paulo / Zurich / Bogota / Ndjamena / New_York.
    check(WorldClock::searchKey(QStringLiteral("São Paulo"))
              == WorldClock::searchKey(QStringLiteral("Sao_Paulo"))
          && WorldClock::searchKey(
                 QString::fromUtf8("Sa\xcc\x83o Paulo"))
                 == QStringLiteral("sao paulo")
          && WorldClock::searchKey(QStringLiteral("Zürich"))
                 == QStringLiteral("zurich")
          && WorldClock::searchKey(QStringLiteral("Bogotá"))
                 == QStringLiteral("bogota")
          && WorldClock::searchKey(QStringLiteral("Reykjavík"))
                 == QStringLiteral("reykjavik")
          && WorldClock::searchKey(QStringLiteral("N'Djamena"))
                 == WorldClock::searchKey(QStringLiteral("Ndjamena"))
          && WorldClock::searchKey(QStringLiteral("New-York"))
                 == WorldClock::searchKey(QStringLiteral("new_york"))
          && WorldClock::searchKey(QStringLiteral("  Buenos   Aires "))
                 == QStringLiteral("buenos aires")
          && WorldClock::searchKey(QStringLiteral("America/New_York"))
                 == QStringLiteral("america new york"),
          "worldclock searchKey folds accents/separators (batch743)");

    // Backend batch1098: sub-minute historical offsets were
    // truncated in every label. Use Paris (retained in slim tzdata) +00:09:21 until
    // 1911 and Monrovia -00:44:30 until 1972, and the meeting
    // planner accepts any YYYY-MM-DD date, so a 1900 conversion
    // stated offsets/diffs/clock-changes that were simply not
    // the zone's offset ("+00:19", "44m" for a 44m30s jump).
    // Seconds show only when the offset actually has them;
    // modern minute-aligned labels above stay byte-identical.
    const QDateTime kolkata1900 =
        utc(1900, 1, 15).toTimeZone(QTimeZone("Asia/Kolkata"));
    const QVariantMap paris1900 = WorldClock::row(
        QStringLiteral("Europe/Paris"), utc(1900, 1, 15),
        kolkata1900, true);
    check(paris1900.value("offset").toString() == "+00:09:21"
              && paris1900.value("diff").toString()
                     == "5h 11m 49s behind you",
          "worldclock batch1098 Paris 1900 offset keeps seconds");
    const QDateTime kolkata1971 =
        utc(1971, 12, 1).toTimeZone(QTimeZone("Asia/Kolkata"));
    const QVariantMap mon1971 = WorldClock::row(
        QStringLiteral("Africa/Monrovia"), utc(1971, 12, 1),
        kolkata1971, true);
    check(mon1971.value("offset").toString() == "-00:44:30"
              && mon1971.value("diff").toString()
                     == "6h 14m 30s behind you"
              && mon1971.value("nextChange").toString()
                     == QStringLiteral(
                            "Clocks go forward 44m 30s · "
                            "Fri 7 Jan 1972"),
          "worldclock batch1098 Monrovia 1971 offset/change keep seconds");
    meet = WorldClock::meetingTimes(
        {QStringLiteral("Europe/Paris"),
         QStringLiteral("Asia/Kolkata"),
         QStringLiteral("Europe/London")},
        QStringLiteral("Europe/Paris"),
        QDate(1900, 1, 15), QTime(12, 0));
    check(meet.value("ok").toBool()
              && meetingRow(meet, "Europe/Paris")
                         .value("offset").toString() == "+00:09:21"
              && meetingRow(meet, "Asia/Kolkata")
                         .value("offset").toString() == "+05:21:10"
              && meetingRow(meet, "Europe/London")
                         .value("offset").toString() == "+00:00"
              && meetingRow(meet, "Asia/Kolkata")
                         .value("time").toString() == "17:11",
          "worldclock batch1098 meeting 1900 offsets keep seconds");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
