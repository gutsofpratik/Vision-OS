// Harness for the in-app alarm due check (GlassAlarm::dueAlarmIds):
// a near-term alarm fires in its minute, two alarms in the same
// minute both fire, fired/disabled/wrong-day alarms do not.
#include "alarmstore.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static QVariantMap alarm(const char* id, const char* time, bool enabled,
                         const char* days) {
    return {{QStringLiteral("id"), QString::fromLatin1(id)},
            {QStringLiteral("time"), QString::fromLatin1(time)},
            {QStringLiteral("label"), QString()},
            {QStringLiteral("enabled"), enabled},
            {QStringLiteral("days"), QString::fromLatin1(days)}};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // Wednesday 2026-12-23 07:30:15 local (weekday 3).
    const QDateTime now(QDate(2026, 12, 23), QTime(7, 30, 15));
    expect(now.date().dayOfWeek() == 3, "fixture is Wednesday");

    const QVariantList alarms = {
        alarm("a", "07:30", true, ""),        // due, every day
        alarm("b", "07:30", true, "3"),       // due, Wednesdays
        alarm("c", "07:30", false, ""),       // disabled
        alarm("d", "07:30", true, "1,2"),     // wrong day
        alarm("e", "07:31", true, ""),        // next minute
        alarm("f", "07:29", true, "never"),   // past minute
        alarm("g", "07:30", true, "never"),   // one-time, due
    };
    const QStringList due = GlassAlarm::dueAlarmIds(alarms, now, {});
    expect(due == QStringList({QStringLiteral("a"), QStringLiteral("b"),
                               QStringLiteral("g")}),
           "all due alarms this minute fire, incl. two+ same minute");

    // Already fired this minute: not again; the rest still fire.
    const QSet<QString> fired = {QStringLiteral("a@2026-12-23 07:30")};
    expect(GlassAlarm::dueAlarmIds(alarms, now, fired)
               == QStringList({QStringLiteral("b"), QStringLiteral("g")}),
           "fired alarm does not re-fire, others still do");

    // A minute later nothing from 07:30 is due; 07:31 is.
    expect(GlassAlarm::dueAlarmIds(alarms, now.addSecs(60), {})
               == QStringList({QStringLiteral("e")}),
           "next minute only its own alarm");

    // Near-term: alarm set for the current minute fires immediately
    // on the next 1 s tick (the QML alarm timer's cadence).
    const QDateTime soon = QDateTime::currentDateTime();
    const QVariantList nearTerm = {
        alarm("n", qPrintable(soon.toString(QStringLiteral("HH:mm"))),
              true, "")};
    expect(GlassAlarm::dueAlarmIds(nearTerm, soon, {})
               == QStringList({QStringLiteral("n")}),
           "near-term alarm due now");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
