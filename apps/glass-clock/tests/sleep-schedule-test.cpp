// Harness for the Sleep Schedule: pure schedule math (alarmstore.h)
// plus ClockBackend integration -- managed "sleep-wake" alarm sync,
// validation, toggle/edit/delete driving the schedule, persistence,
// and load-time reconciliation. The runner points
// GLASS_CLOCK_DATA_DIR at a fresh temp dir; nothing real is touched.
#include "alarmstore.h"
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectEq(const QString& got, const QString& want,
                     const char* what) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %s want %s\n", what, qPrintable(got),
                    qPrintable(want));
    }
}

using GlassAlarm::SleepSchedule;
static SleepSchedule sched(const char* bed, const char* wake,
                           const char* days, bool enabled = true) {
    SleepSchedule s;
    s.enabled = enabled;
    s.bedtime = QTime::fromString(QString::fromLatin1(bed),
                                  QStringLiteral("HH:mm"));
    s.wakeTime = QTime::fromString(QString::fromLatin1(wake),
                                   QStringLiteral("HH:mm"));
    s.days = QString::fromLatin1(days);
    return s;
}
static QDateTime dt(const char* iso) {
    return QDateTime::fromString(QString::fromLatin1(iso), Qt::ISODate);
}
static QString iso(const QDateTime& when) {
    return when.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

static void pureTests() {
    // Duration crosses midnight; after-midnight bedtime stays same-day.
    expect(GlassAlarm::sleepDurationMinutes(QTime(23, 0), QTime(7, 0)) == 480,
           "23:00->07:00 is 8h");
    expect(GlassAlarm::sleepDurationMinutes(QTime(1, 0), QTime(9, 30)) == 510,
           "01:00->09:30 is 8.5h");
    expect(GlassAlarm::sleepDurationMinutes(QTime(7, 0), QTime(7, 0)) == -1,
           "equal times invalid");
    expectEq(GlassAlarm::sleepDurationLabel(480), QStringLiteral("8 hr"),
             "label 8 hr");
    expectEq(GlassAlarm::sleepDurationLabel(450),
             QStringLiteral("7 hr 30 min"), "label 7 hr 30 min");

    // Validation: swapped pair (>16h), too short, bad days.
    QString err;
    expect(!GlassAlarm::validSleepSchedule(sched("06:00", "23:30", "1"), &err)
               && !err.isEmpty(),
           "17.5h rejected with reason");
    expect(!GlassAlarm::validSleepSchedule(sched("23:00", "23:30", "1")),
           "30min rejected");
    expect(GlassAlarm::validSleepSchedule(sched("23:00", "07:00", "")),
           "daily schedule valid");
    expect(!GlassAlarm::validSleepSchedule(sched("23:00", "07:00", "never")),
           "never is not a schedule");
    expect(!GlassAlarm::validSleepSchedule(sched("25:00", "07:00", "1")),
           "invalid bedtime rejected");

    // Day normalisation: sort, dedupe, all-seven -> "" (daily).
    QString days;
    expect(GlassAlarm::normalizeSleepDays(QStringLiteral("5,1,5,3"), &days)
               && days == QStringLiteral("1,3,5"),
           "days sorted+deduped");
    expect(GlassAlarm::normalizeSleepDays(
               QStringLiteral("1,2,3,4,5,6,7"), &days) && days.isEmpty(),
           "all seven -> daily");
    expect(!GlassAlarm::normalizeSleepDays(QStringLiteral("1,8"), &days),
           "day 8 rejected");
    expect(!GlassAlarm::normalizeSleepDays(QStringLiteral("1,,2"), &days),
           "empty token rejected");

    // 2026-12-18 is a Friday, 2026-12-21 the next Monday.
    const SleepSchedule weekdays = sched("23:00", "07:00", "1,2,3,4,5");
    expectEq(iso(GlassAlarm::nextSleepWake(weekdays, dt("2026-12-18T08:00"))),
             QStringLiteral("2026-12-21 07:00"),
             "weekday wake skips the weekend");
    expectEq(iso(GlassAlarm::nextSleepBedtime(weekdays,
                                              dt("2026-12-18T08:00"))),
             QStringLiteral("2026-12-20 23:00"),
             "Monday wake -> Sunday-night bedtime");
    expectEq(iso(GlassAlarm::nextSleepBedtime(weekdays,
                                              dt("2026-12-20T22:00"))),
             QStringLiteral("2026-12-20 23:00"),
             "bedtime later tonight");
    // Inside the window, next bedtime is the next night, not the past.
    expectEq(iso(GlassAlarm::nextSleepBedtime(weekdays,
                                              dt("2026-12-21T01:00"))),
             QStringLiteral("2026-12-21 23:00"),
             "in-window -> next night's bedtime");
    // After-midnight bedtime belongs to the wake day itself.
    const SleepSchedule late = sched("01:00", "09:00", "1");
    expectEq(iso(GlassAlarm::nextSleepBedtime(late, dt("2026-12-20T20:00"))),
             QStringLiteral("2026-12-21 01:00"),
             "01:00 bedtime is Monday morning");
    // Strictly-after semantics at the exact wake minute.
    expectEq(iso(GlassAlarm::nextSleepWake(weekdays, dt("2026-12-21T07:00"))),
             QStringLiteral("2026-12-22 07:00"),
             "wake exactly now -> next occurrence");

    expect(GlassAlarm::inSleepWindow(weekdays, dt("2026-12-20T23:30")),
           "23:30 Sunday is in Monday's window");
    expect(GlassAlarm::inSleepWindow(weekdays, dt("2026-12-21T06:59")),
           "06:59 Monday still in window");
    expect(!GlassAlarm::inSleepWindow(weekdays, dt("2026-12-21T07:00")),
           "wake minute ends the window");
    expect(!GlassAlarm::inSleepWindow(weekdays, dt("2026-12-19T23:30")),
           "Saturday night has no Sunday wake");
    expect(!GlassAlarm::inSleepWindow(
               sched("23:00", "07:00", "1,2,3,4,5", false),
               dt("2026-12-20T23:30")),
           "disabled schedule has no window");

    // Bedtime reminder: due in [bedtime-30min, bedtime) only.
    // Weekday wakes: Sunday 2026-12-20 23:00 is a bedtime,
    // Saturday night is not (no Sunday wake).
    expectEq(iso(GlassAlarm::bedtimeReminderDue(
                     weekdays, dt("2026-12-20T22:45"))),
             QStringLiteral("2026-12-20 23:00"),
             "reminder due 15 min before bedtime");
    expectEq(iso(GlassAlarm::bedtimeReminderDue(
                     weekdays, dt("2026-12-20T22:30"))),
             QStringLiteral("2026-12-20 23:00"),
             "reminder due exactly at lead time");
    expect(!GlassAlarm::bedtimeReminderDue(
                weekdays, dt("2026-12-20T22:29")).isValid(),
           "no reminder before the window");
    expect(!GlassAlarm::bedtimeReminderDue(
                weekdays, dt("2026-12-20T23:00")).isValid(),
           "no late reminder at/after bedtime");
    expect(!GlassAlarm::bedtimeReminderDue(
                weekdays, dt("2026-12-19T22:45")).isValid(),
           "no reminder on a non-schedule night");
    expectEq(iso(GlassAlarm::nextBedtimeReminder(
                     weekdays, dt("2026-12-20T22:00"))),
             QStringLiteral("2026-12-20 22:30"),
             "next reminder tonight");
    expectEq(iso(GlassAlarm::nextBedtimeReminder(
                     weekdays, dt("2026-12-20T22:45"))),
             QStringLiteral("2026-12-21 22:30"),
             "inside window: next reminder is tomorrow night");
    SleepSchedule noReminder = weekdays;
    noReminder.reminder = false;
    expect(!GlassAlarm::bedtimeReminderDue(
                noReminder, dt("2026-12-20T22:45")).isValid()
               && !GlassAlarm::nextBedtimeReminder(
                       noReminder, dt("2026-12-20T22:00")).isValid(),
           "reminder off: never due, never armed");
    expect(!GlassAlarm::bedtimeReminderDue(
                sched("23:00", "07:00", "1,2,3,4,5", false),
                dt("2026-12-20T22:45")).isValid(),
           "schedule off: no reminder");
}

static QJsonObject readSettings() {
    QFile f(GlassAlarm::settingsPath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    return doc.isArray() && !doc.array().isEmpty()
        ? doc.array().first().toObject() : QJsonObject{};
}
static QVariantMap wakeRow(const ClockBackend& backend) {
    for (const QVariant& v : backend.alarms())
        if (v.toMap().value(QStringLiteral("id")).toString()
                == GlassAlarm::sleepWakeAlarmId())
            return v.toMap();
    return {};
}

static void backendTests() {
    {
        ClockBackend backend;
        expect(!backend.sleepEnabled(), "fresh: schedule off");
        expect(backend.alarms().isEmpty(), "fresh: no alarm rows");
        expectEq(backend.bedtime(), QStringLiteral("23:00"),
                 "fresh: default bedtime");
        expect(backend.sleepSummary().contains(
                   QStringLiteral("Wake alarm off")),
               "fresh: summary says off");

        backend.saveSleepSchedule(true, QStringLiteral("23:00"),
                                  QStringLiteral("07:00"),
                                  QStringLiteral("1,2,3,4,5"));
        expect(backend.sleepEnabled() && backend.error().isEmpty(),
               "enable: on, no error");
        const QVariantMap row = wakeRow(backend);
        expect(row.value(QStringLiteral("enabled")).toBool()
                   && row.value(QStringLiteral("time")).toString()
                          == QStringLiteral("07:00")
                   && row.value(QStringLiteral("label")).toString()
                          == QStringLiteral("Wake Up")
                   && row.value(QStringLiteral("kind")).toString()
                          == QStringLiteral("sleep-wake"),
               "enable: managed Wake Up row armed");
        expect(readSettings().value(QStringLiteral("sleepEnabled")).toBool(),
               "enable: persisted in settings.json");
        expect(backend.sleepSummary().contains(QStringLiteral("8 hr in bed")),
               "summary: duration shown");

        // Invalid pair changes nothing.
        backend.saveSleepSchedule(true, QStringLiteral("06:00"),
                                  QStringLiteral("23:30"),
                                  QStringLiteral("1,2,3,4,5"));
        expect(!backend.error().isEmpty()
                   && backend.wakeTime() == QStringLiteral("07:00"),
               "invalid: rejected, wake unchanged");

        // Toggling the Wake Up row drives the schedule.
        backend.toggleAlarm(GlassAlarm::sleepWakeAlarmId());
        expect(!backend.sleepEnabled()
                   && !wakeRow(backend)
                           .value(QStringLiteral("enabled")).toBool(),
               "row toggle off: schedule off, row kept disabled");
        backend.toggleAlarm(GlassAlarm::sleepWakeAlarmId());
        expect(backend.sleepEnabled(), "row toggle on: schedule on");

        // Editing the row edits the wake side; Never is refused.
        backend.editAlarm(GlassAlarm::sleepWakeAlarmId(),
                          QStringLiteral("06:30"), QStringLiteral("Ignored"),
                          QStringLiteral("1,2,3,4,5,6,7"));
        expect(backend.wakeTime() == QStringLiteral("06:30")
                   && backend.sleepDays().isEmpty()
                   && wakeRow(backend).value(QStringLiteral("label"))
                              .toString() == QStringLiteral("Wake Up"),
               "row edit: wake+daily adopted, label stays Wake Up");
        backend.editAlarm(GlassAlarm::sleepWakeAlarmId(),
                          QStringLiteral("06:30"), QString(),
                          QStringLiteral("never"));
        expect(!backend.error().isEmpty()
                   && backend.wakeTime() == QStringLiteral("06:30"),
               "row edit Never: refused");

        // Deleting the row turns the schedule off.
        backend.removeAlarm(GlassAlarm::sleepWakeAlarmId());
        expect(!backend.sleepEnabled() && backend.alarms().isEmpty(),
               "row delete: schedule off, row gone");

        // Re-enable for the persistence checks below.
        backend.saveSleepSchedule(true, QStringLiteral("22:30"),
                                  QStringLiteral("06:30"),
                                  QStringLiteral("1,2,3,4,5"));
        expect(backend.sleepEnabled(), "re-enable for persistence");
    }
    {
        ClockBackend backend; // same data dir: reload + reconcile
        expect(backend.sleepEnabled()
                   && backend.bedtime() == QStringLiteral("22:30")
                   && backend.alarms().size() == 1,
               "reload: schedule + single Wake Up row, no duplicate");
    }
    // Drift: row disabled behind the app's back -> schedule adopts it.
    {
        QList<GlassAlarm::Alarm> alarms;
        expect(GlassAlarm::loadAlarms(GlassAlarm::alarmsPath(), alarms)
                   && alarms.size() == 1,
               "drift setup: one stored alarm");
        alarms[0].enabled = false;
        expect(GlassAlarm::saveAlarms(GlassAlarm::alarmsPath(), alarms),
               "drift setup: row disabled on disk");
        ClockBackend backend;
        expect(!backend.sleepEnabled(),
               "drift: disabled row turns schedule off on load");
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (qgetenv("GLASS_CLOCK_DATA_DIR").isEmpty()) {
        std::printf("GLASS_CLOCK_DATA_DIR must point at a temp dir\n");
        return 2;
    }
    pureTests();
    backendTests();
    {
        // Bedtime reminder toggle persists and the daemon's own
        // loader reads the same settings file.
        ClockBackend backend;
        expect(backend.sleepReminder(),
               "reminder: default on");
        backend.saveSleepReminder(false);
        expect(!backend.sleepReminder()
                   && !readSettings()
                           .value(QStringLiteral("sleepReminder"))
                           .toBool(true),
               "reminder: off persisted to settings.json");
        expect(!GlassAlarm::loadSleepSchedule().reminder,
               "reminder: daemon loader reads off");
        backend.saveSleepReminder(true);
        expect(GlassAlarm::loadSleepSchedule().reminder,
               "reminder: daemon loader reads on again");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
