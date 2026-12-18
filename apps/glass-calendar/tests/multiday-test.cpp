// Backend harness: multi-day events (all-day span, overnight timed,
// recurring span + EXDATE, validation, legacy-update span keeping,
// upcoming/search while running, persistence reload). Data lands in
// the throwaway XDG_DATA_HOME the runner script sets. Run via
// tests/run-multiday-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QVariantMap onlyOn(CalendarBackend& b, const QString& date,
                          const QString& title) {
    for (const QVariant& v : b.eventsOn(date)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("title")).toString() == title) return m;
    }
    return {};
}
static int countOn(CalendarBackend& b, const QString& date,
                   const QString& title) {
    int n = 0;
    for (const QVariant& v : b.eventsOn(date))
        if (v.toMap().value(QStringLiteral("title")).toString() == title) ++n;
    return n;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    {
        CalendarBackend b;

        // All-day span Thu 2026-12-24 .. Sun 2026-12-27.
        const QString trip = b.addEventEx(
            QStringLiteral("Trip"), QStringLiteral("2026-12-24"),
            QString(), QString(), QString(), QString(),
            QStringLiteral("orange"), QString(), {}, QStringLiteral("2026-12-27"));
        check(!trip.isEmpty(), "all-day multi-day event created");
        check(countOn(b, "2026-12-23", "Trip") == 0, "not shown before span");
        check(countOn(b, "2026-12-24", "Trip") == 1, "shown on first day");
        check(countOn(b, "2026-12-25", "Trip") == 1, "shown on middle day");
        check(countOn(b, "2026-12-27", "Trip") == 1, "shown on last day");
        check(countOn(b, "2026-12-28", "Trip") == 0, "not shown after span");
        const QVariantMap mid = onlyOn(b, "2026-12-26", "Trip");
        check(mid.value(QStringLiteral("isMultiDay")).toBool()
                  && mid.value(QStringLiteral("spanDays")).toInt() == 4
                  && mid.value(QStringLiteral("spanIndex")).toInt() == 2
                  && !mid.value(QStringLiteral("isSpanStart")).toBool()
                  && !mid.value(QStringLiteral("isSpanEnd")).toBool()
                  && mid.value(QStringLiteral("date")).toString()
                         == QStringLiteral("2026-12-24")
                  && mid.value(QStringLiteral("endDate")).toString()
                         == QStringLiteral("2026-12-27"),
              "middle day annotated day 3 of 4 with real range");
        check(b.hasEvents(QStringLiteral("2026-12-25")),
              "hasEvents sees a covered middle day");

        // A range wholly inside the span returns the event once.
        int inRange = 0;
        for (const QVariant& v : b.eventsInRange(QStringLiteral("2026-12-25"),
                                                 QStringLiteral("2026-12-26")))
            if (v.toMap().value(QStringLiteral("title")).toString()
                == QStringLiteral("Trip"))
                ++inRange;
        check(inRange == 1, "eventsInRange inside span returns it once");
        // Upcoming from a middle day includes the running event.
        bool upcomingHasTrip = false;
        for (const QVariant& v : b.upcoming(QStringLiteral("2026-12-26"), 10))
            if (v.toMap().value(QStringLiteral("title")).toString()
                == QStringLiteral("Trip"))
                upcomingHasTrip = true;
        check(upcomingHasTrip, "upcoming includes still-running span");

        // Overnight timed: 23:00 -> 01:00 next day is valid only
        // because the end date is later.
        const QString night = b.addEventEx(
            QStringLiteral("Night shift"), QStringLiteral("2026-12-24"),
            QStringLiteral("23:00"), QStringLiteral("01:00"), QString(),
            QString(), QStringLiteral("violet"), QString(), {},
            QStringLiteral("2026-12-25"));
        check(!night.isEmpty(), "overnight timed event created");
        check(countOn(b, "2026-12-25", "Night shift") == 1,
              "overnight event shown on its end day");
        check(b.addEventEx(QStringLiteral("Bad"), QStringLiteral("2026-12-24"),
                           QStringLiteral("23:00"), QStringLiteral("01:00"),
                           QString(), QString(), QStringLiteral("blue"),
                           QString(), {}, QString())
                  .isEmpty()
                  && b.error().contains(QStringLiteral("End time")),
              "same-day end before start still refused");
        check(b.addEventEx(QStringLiteral("Bad"), QStringLiteral("2026-12-24"),
                           QString(), QString(), QString(), QString(),
                           QStringLiteral("blue"), QString(), {},
                           QStringLiteral("2026-12-23"))
                  .isEmpty()
                  && b.error().contains(QStringLiteral("before the start")),
              "end date before start refused");
        check(b.addEventEx(QStringLiteral("Bad"), QStringLiteral("2026-12-24"),
                           QString(), QString(), QString(), QString(),
                           QStringLiteral("blue"), QString(), {},
                           QStringLiteral("24-12-2026"))
                  .isEmpty()
                  && b.error().contains(QStringLiteral("end date")),
              "malformed end date refused");

        // Recurring Fri..Sun span, 3 weeks from Fri 2026-12-25.
        const QString weekend = b.addEventEx(
            QStringLiteral("Weekend"), QStringLiteral("2026-12-25"),
            QString(), QString(), QString(), QString(),
            QStringLiteral("green"),
            QStringLiteral("FREQ=WEEKLY;COUNT=3"), {},
            QStringLiteral("2026-12-27"));
        check(!weekend.isEmpty(), "recurring multi-day event created");
        const QVariantMap sat2 = onlyOn(b, "2027-01-02", "Weekend");
        check(!sat2.isEmpty()
                  && sat2.value(QStringLiteral("date")).toString()
                         == QStringLiteral("2027-01-01")
                  && sat2.value(QStringLiteral("endDate")).toString()
                         == QStringLiteral("2027-01-03")
                  && sat2.value(QStringLiteral("spanIndex")).toInt() == 1,
              "2nd occurrence spans its own Fri..Sun");
        check(countOn(b, "2027-01-16", "Weekend") == 0,
              "no occurrence after COUNT is exhausted");
        // EXDATE the 2nd occurrence: its whole span disappears.
        check(b.updateEventEx(weekend, QStringLiteral("Weekend"),
                              QStringLiteral("2026-12-25"), QString(),
                              QString(), QString(), QString(),
                              QStringLiteral("green"),
                              QStringLiteral("FREQ=WEEKLY;COUNT=3"),
                              {QStringLiteral("2027-01-01")},
                              QStringLiteral("series"), QString(),
                              QStringLiteral("2026-12-27")),
              "series update with EXDATE saved");
        check(countOn(b, "2027-01-02", "Weekend") == 0
                  && countOn(b, "2026-12-26", "Weekend") == 1,
              "EXDATE removes the whole span, others stay");

        // Legacy updateEvent must not strip the span; moving the
        // start keeps the same number of days.
        check(b.updateEvent(trip, QStringLiteral("Trip"),
                            QStringLiteral("2027-02-10"), QString(), QString(),
                            QString(), QString(), QStringLiteral("orange")),
              "legacy update saved");
        check(countOn(b, "2027-02-13", "Trip") == 1
                  && countOn(b, "2027-02-14", "Trip") == 0,
              "legacy update kept the 4-day span from the new start");

        // Shrinking to a single day via the editor path.
        check(b.updateEventEx(trip, QStringLiteral("Trip"),
                              QStringLiteral("2027-02-10"), QString(),
                              QString(), QString(), QString(),
                              QStringLiteral("orange"), QString(), {},
                              QStringLiteral("series"), QString(),
                              QStringLiteral("2027-02-10")),
              "shrink-to-single-day update saved");
        const QVariantMap single = onlyOn(b, "2027-02-10", "Trip");
        check(!single.value(QStringLiteral("isMultiDay")).toBool()
                  && single.value(QStringLiteral("endDate")).toString().isEmpty()
                  && countOn(b, "2027-02-11", "Trip") == 0,
              "same-day end stored as single day");
        // Restore the span for the persistence check below.
        check(b.updateEventEx(trip, QStringLiteral("Trip"),
                              QStringLiteral("2027-02-10"), QString(),
                              QString(), QString(), QString(),
                              QStringLiteral("orange"), QString(), {},
                              QStringLiteral("series"), QString(),
                              QStringLiteral("2027-02-12")),
              "span restored for reload check");
    }
    {
        CalendarBackend reloaded;
        const QVariantMap m = onlyOn(reloaded, "2027-02-11", "Trip");
        check(m.value(QStringLiteral("isMultiDay")).toBool()
                  && m.value(QStringLiteral("spanDays")).toInt() == 3,
              "span survives a reload from events.json");
        bool searchHasSpan = false;
        for (const QVariant& v : reloaded.search(QStringLiteral("Weekend"))) {
            const QVariantMap hit = v.toMap();
            if (hit.value(QStringLiteral("isMultiDay")).toBool()
                && hit.value(QStringLiteral("spanDays")).toInt() == 3)
                searchHasSpan = true;
        }
        check(searchHasSpan, "search hit carries the span");
    }
    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
