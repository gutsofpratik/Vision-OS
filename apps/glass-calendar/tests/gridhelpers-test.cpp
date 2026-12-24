// Backend harness: calendar grid helpers (monthInfo / daysInMonth /
// weekDates / dateLabel / daysBetween) must never fabricate a
// calendar fact for invalid input: no invented 30-day month, no
// silent substitution of the current week, no verbatim echo of an
// invalid (possibly huge/bidi) date string into labels, and no
// unbounded format string expanded on the GUI thread.
#include "backend.h"
#include <QCoreApplication>
#include <QDate>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool blankWeek(const QVariantList& days) {
    if (days.size() != 7) return false;
    for (const QVariant& v : days) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("date")).toString().isEmpty()
            || m.value(QStringLiteral("day")).toInt() != 0
            || !m.value(QStringLiteral("weekdayName")).toString().isEmpty()
            || m.value(QStringLiteral("isToday")).toBool())
            return false;
    }
    return true;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    CalendarBackend b;
    const QString huge(100000, QLatin1Char('9'));

    // Valid inputs keep working exactly.
    check(b.daysInMonth(2024, 2) == 29, "leap February has 29 days");
    check(b.daysInMonth(2026, 2) == 28, "common February has 28 days");
    check(b.monthInfo(2026, 12).value(QStringLiteral("days")).toInt() == 31,
          "monthInfo December days");
    const QVariantList week = b.weekDates(QStringLiteral("2026-12-24"));
    check(week.size() == 7
              && week.at(0).toMap().value(QStringLiteral("date")).toString()
                     == QStringLiteral("2026-12-21")
              && week.at(6).toMap().value(QStringLiteral("date")).toString()
                     == QStringLiteral("2026-12-27"),
          "weekDates Monday..Sunday for a valid date");
    check(b.dateLabel(QStringLiteral("2026-12-24"),
                      QStringLiteral("ddd d MMM yyyy"))
              .contains(QStringLiteral("24")),
          "dateLabel valid date");
    check(b.daysBetween(QStringLiteral("2026-12-24"),
                        QStringLiteral("2026-12-27")) == 3,
          "daysBetween valid range");
    check(b.daysBetween(QStringLiteral("2026-12-27"),
                        QStringLiteral("2026-12-24")) == -3,
          "daysBetween reversed range");

    // Invalid inputs: honest empties/zero, never fabricated facts.
    check(b.daysInMonth(2026, 13) == 0, "daysInMonth month 13 is 0, not 30");
    check(b.daysInMonth(2026, 0) == 0, "daysInMonth month 0 is 0, not 30");
    check(b.daysInMonth(2026, -1) == 0, "daysInMonth month -1 is 0, not 30");
    check(b.monthInfo(2026, 13).isEmpty(), "monthInfo month 13 empty");
    check(blankWeek(b.weekDates(QStringLiteral("not-a-date"))),
          "weekDates invalid date is a blank week, not the current week");
    check(blankWeek(b.weekDates(QStringLiteral("2026-02-30"))),
          "weekDates Feb 30 is a blank week");
    check(blankWeek(b.weekDates(huge)), "weekDates huge input is a blank week");
    check(b.dateLabel(QStringLiteral("not-a-date"),
                      QStringLiteral("d MMM")).isEmpty(),
          "dateLabel invalid date is empty, not echoed verbatim");
    check(b.dateLabel(QStringLiteral("2026-02-30"),
                      QStringLiteral("d MMM")).isEmpty(),
          "dateLabel Feb 30 is empty");
    check(b.dateLabel(huge, QStringLiteral("d MMM")).isEmpty(),
          "dateLabel huge date is empty");
    check(b.dateLabel(QStringLiteral("2026-12-24"), huge).isEmpty(),
          "dateLabel huge format refused, not expanded");
    check(b.dateLabel(QStringLiteral("2026-12-24"), QString()).isEmpty(),
          "dateLabel empty format empty");
    check(b.daysBetween(huge, QStringLiteral("2026-12-24")) == 0,
          "daysBetween huge input 0");
    check(b.daysBetween(QStringLiteral("2026-02-30"),
                        QStringLiteral("2026-12-24")) == 0,
          "daysBetween invalid input 0");

    std::printf(failures ? "%d failure(s)\n" : "all pass\n", failures);
    return failures ? 1 : 0;
}
