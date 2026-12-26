// Backend batch1008: a malformed RRULE UNTIL time was silently
// dropped, widening the series to the whole UNTIL date (and junk
// after the date was accepted outright), instead of the named
// error every other bad recurrence part gets. Valid compact,
// dashed/colon, and Z forms must keep working. Harness NOT VM.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    CalendarBackend b;
    const QString start = QStringLiteral("2026-12-26");
    auto ok = [&](const char* until) {
        return b.validateRecurrence(
                   QStringLiteral("FREQ=DAILY;UNTIL=") + QLatin1String(until),
                   start)
            .isEmpty();
    };
    // Malformed UNTIL values: refused with a named error, never
    // widened to date-only or accepted with junk attached.
    check("UNTIL hour 25 refused", !ok("20261231T250000"));
    check("UNTIL minute 99 refused", !ok("20261231T099900"));
    check("UNTIL second 99 refused", !ok("20261231T090099"));
    check("UNTIL short time refused", !ok("20261231T0900"));
    check("UNTIL junk after date refused", !ok("20261231JUNK"));
    check("UNTIL junk after time refused", !ok("20261231T090000XYZ"));
    check("UNTIL double Z refused", !ok("20261231T090000ZZ"));
    check("UNTIL date with Z refused", !ok("20261231Z"));
    check("UNTIL bad month refused", !ok("20261331"));
    check("UNTIL bad day refused", !ok("20261232"));
    // Valid forms keep working exactly as before.
    check("UNTIL compact date ok", ok("20261231"));
    check("UNTIL compact datetime ok", ok("20261231T090000"));
    check("UNTIL compact Z datetime ok", ok("20261231T090000Z"));
    check("UNTIL dashed date ok", ok("2026-12-31"));
    check("UNTIL dashed colon datetime ok", ok("2026-12-31T09:00:00"));
    check("UNTIL dashed colon Z ok", ok("2026-12-31T09:00:00Z"));
    // A refused rule creates no event; a valid timed UNTIL still
    // bounds the series (09:00 event, UNTIL 08:00 that day: the
    // 31st occurrence is out, the 30th is in).
    const QString bad = b.addEventEx(
        QStringLiteral("BadUntil"), start, QStringLiteral("09:00"),
        QStringLiteral("09:30"), QString(), QString(),
        QStringLiteral("green"),
        QStringLiteral("FREQ=DAILY;UNTIL=20261231T250000"), {},
        QString());
    check("malformed UNTIL event refused", bad.isEmpty());
    const QString good = b.addEventEx(
        QStringLiteral("GoodUntil"), start, QStringLiteral("09:00"),
        QStringLiteral("09:30"), QString(), QString(),
        QStringLiteral("green"),
        QStringLiteral("FREQ=DAILY;UNTIL=20261231T080000"), {},
        QString());
    check("valid timed UNTIL event created", !good.isEmpty());
    auto countOn = [&](const char* date) {
        int n = 0;
        for (const QVariant& v : b.eventsOn(QLatin1String(date)))
            if (v.toMap().value(QStringLiteral("title")).toString()
                == QStringLiteral("GoodUntil"))
                ++n;
        return n;
    };
    check("occurrence before UNTIL day present",
          countOn("2026-12-30") == 1);
    check("occurrence after UNTIL time absent",
          countOn("2026-12-31") == 0);
    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
