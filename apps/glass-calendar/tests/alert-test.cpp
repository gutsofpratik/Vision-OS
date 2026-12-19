// Backend harness: event alerts (alertMinutes). Create/update at
// every scope, legacy-update preservation, invalid offsets refused,
// persistence across reload, VALARM export, and foreign .ics import
// (modelled DISPLAY alarm becomes alertMinutes; audio/positive
// triggers ride through verbatim). Data lands in the throwaway
// XDG_DATA_HOME the runner sets. Run via tests/run-alert-test.sh.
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
static QVariantMap onlyOn(CalendarBackend& b, const QString& date,
                          const QString& title) {
    for (const QVariant& v : b.eventsOn(date)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("title")).toString() == title) return m;
    }
    return {};
}
static int alertOf(const QVariantMap& m) {
    return m.value(QStringLiteral("alertMinutes"), -99).toInt();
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
    QString standup;
    {
        CalendarBackend b;
        standup = b.addEventEx(
            QStringLiteral("Standup"), QStringLiteral("2026-12-21"),
            QStringLiteral("09:00"), QStringLiteral("09:30"),
            QString(), QString(), QStringLiteral("green"),
            QStringLiteral("FREQ=WEEKLY;COUNT=4"), {}, QString(), 15);
        check(!standup.isEmpty(), "recurring event with alert created");
        check(alertOf(onlyOn(b, "2026-12-28", "Standup")) == 15,
              "later occurrence carries the alert");
        check(b.addEventEx(QStringLiteral("Bad"),
                           QStringLiteral("2026-12-21"),
                           QStringLiteral("09:00"), QStringLiteral("10:00"),
                           QString(), QString(), QStringLiteral("blue"),
                           QString(), {}, QString(), 40321).isEmpty()
                  && b.error().contains(QStringLiteral("Alert")),
              "alert beyond 4 weeks refused by name");
        check(b.addEventEx(QStringLiteral("Bad"),
                           QStringLiteral("2026-12-21"),
                           QStringLiteral("09:00"), QStringLiteral("10:00"),
                           QString(), QString(), QStringLiteral("blue"),
                           QString(), {}, QString(), -2).isEmpty(),
              "negative alert other than none refused");

        // Single-occurrence edit: override gets its own alert, the
        // series keeps 15.
        check(b.updateEventEx(standup, QStringLiteral("Standup"),
                              QStringLiteral("2026-12-28"),
                              QStringLiteral("10:00"),
                              QStringLiteral("10:30"), QString(), QString(),
                              QStringLiteral("green"),
                              QStringLiteral("FREQ=WEEKLY;COUNT=4"), {},
                              QStringLiteral("occurrence"),
                              QStringLiteral("2026-12-28"), QString(), 60),
              "occurrence edit with different alert");
        check(alertOf(onlyOn(b, "2026-12-28", "Standup")) == 60,
              "override occurrence alerts 1 hour before");
        check(alertOf(onlyOn(b, "2027-01-04", "Standup")) == 15,
              "rest of series still alerts 15 minutes before");

        // Legacy updateEvent has no alert parameter: it must not
        // strip the existing one.
        const QString plain = b.addEventEx(
            QStringLiteral("Dentist"), QStringLiteral("2026-12-22"),
            QStringLiteral("14:00"), QStringLiteral("15:00"),
            QString(), QString(), QStringLiteral("red"),
            QString(), {}, QString(), 1440);
        check(b.updateEvent(plain, QStringLiteral("Dentist"),
                            QStringLiteral("2026-12-22"),
                            QStringLiteral("14:30"),
                            QStringLiteral("15:30"), QString(), QString(),
                            QStringLiteral("red")),
              "legacy update succeeds");
        check(alertOf(onlyOn(b, "2026-12-22", "Dentist")) == 1440,
              "legacy update preserves the alert");

        check(b.alertLabel(-1) == QStringLiteral("None")
                  && b.alertLabel(0)
                         == QStringLiteral("At time of event")
                  && b.alertLabel(15)
                         == QStringLiteral("15 minutes before")
                  && b.alertLabel(60) == QStringLiteral("1 hour before")
                  && b.alertLabel(120)
                         == QStringLiteral("2 hours before")
                  && b.alertLabel(1440)
                         == QStringLiteral("1 day before"),
              "alert labels");

        // Export: modelled alert becomes a VALARM.
        const QVariantMap exp = b.exportIcs(dir + "/alerts.ics").toMap();
        check(exp.value(QStringLiteral("ok")).toBool(), "export ok");
        const QString ics = readAll(exp.value(QStringLiteral("path"))
                                        .toString());
        check(ics.contains(QStringLiteral("BEGIN:VALARM"))
                  && ics.contains(QStringLiteral("TRIGGER:-PT15M"))
                  && ics.contains(QStringLiteral("TRIGGER:-P1D")),
              "export writes VALARM triggers");
    }
    {
        // Reload from disk: alerts persist.
        CalendarBackend b;
        check(alertOf(onlyOn(b, "2026-12-21", "Standup")) == 15,
              "alert persists across reload");

        // Foreign import: DISPLAY/-PT30M modelled; AUDIO and a
        // positive (after-start) trigger preserved verbatim.
        QFile f(dir + "/foreign.ics");
        check(f.open(QIODevice::WriteOnly), "foreign file written");
        f.write(
            "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n"
            "PRODID:-//Foreign//EN\r\n"
            "BEGIN:VEVENT\r\nUID:foreign-1@example.com\r\n"
            "DTSTAMP:20261219T000000Z\r\n"
            "DTSTART:20261224T090000\r\nDTEND:20261224T100000\r\n"
            "SUMMARY:Foreign alert\r\n"
            "BEGIN:VALARM\r\nACTION:DISPLAY\r\nTRIGGER:-PT30M\r\n"
            "DESCRIPTION:Foreign alert\r\nEND:VALARM\r\n"
            "BEGIN:VALARM\r\nACTION:AUDIO\r\nTRIGGER:-PT5M\r\n"
            "END:VALARM\r\n"
            "END:VEVENT\r\n"
            "BEGIN:VEVENT\r\nUID:foreign-2@example.com\r\n"
            "DTSTAMP:20261219T000000Z\r\n"
            "DTSTART:20261225T090000\r\nDTEND:20261225T100000\r\n"
            "SUMMARY:After-start trigger\r\n"
            "BEGIN:VALARM\r\nACTION:DISPLAY\r\nTRIGGER:PT10M\r\n"
            "DESCRIPTION:After-start trigger\r\nEND:VALARM\r\n"
            "END:VEVENT\r\n"
            "END:VCALENDAR\r\n");
        f.close();
        const QVariantMap imp = b.importIcs(dir + "/foreign.ics").toMap();
        check(imp.value(QStringLiteral("ok")).toBool()
                  && imp.value(QStringLiteral("added")).toInt() == 2,
              "foreign import adds both events");
        check(alertOf(onlyOn(b, "2026-12-24", "Foreign alert")) == 30,
              "imported DISPLAY alarm becomes alertMinutes");
        check(alertOf(onlyOn(b, "2026-12-25", "After-start trigger"))
                  == -1,
              "positive trigger is not modelled as an alert");

        // Re-export: modelled alarm regenerated once, unmodelled
        // ones still verbatim (no duplication, no loss).
        const QVariantMap exp2 = b.exportIcs(dir + "/again.ics").toMap();
        const QString ics2 = readAll(exp2.value(QStringLiteral("path"))
                                         .toString());
        check(ics2.count(QStringLiteral("TRIGGER:-PT30M")) == 1
                  && ics2.contains(QStringLiteral("ACTION:AUDIO"))
                  && ics2.contains(QStringLiteral("TRIGGER:PT10M")),
              "re-export keeps unmodelled alarms, no duplicate");
    }
    std::printf("%s (%d failure%s)\n", failures ? "FAIL" : "ALL PASS",
                failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
