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
#include <QVariantList>
#include <QVariantMap>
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


static void perDayPureTests() {
    // Weekday base + Saturday lie-in (custom day outside base days).
    SleepSchedule s = sched("23:00", "07:00", "1,2,3,4,5");
    s.perDay.insert(6, {false, QTime(0, 30), QTime(9, 0)});
    expect(GlassAlarm::validSleepSchedule(s), "per-day: Sat custom valid");
    // Fri 2026-12-18 08:00 -> Saturday's custom wake, not Monday's.
    expectEq(iso(GlassAlarm::nextSleepWake(s, dt("2026-12-18T08:00"))),
             QStringLiteral("2026-12-19 09:00"),
             "per-day: Saturday custom wake");
    expectEq(iso(GlassAlarm::nextSleepBedtime(s, dt("2026-12-18T08:00"))),
             QStringLiteral("2026-12-19 00:30"),
             "per-day: Saturday after-midnight bedtime");
    expect(GlassAlarm::inSleepWindow(s, dt("2026-12-19T01:00")),
           "per-day: Saturday 01:00 in custom window");
    expect(!GlassAlarm::inSleepWindow(s, dt("2026-12-20T01:00")),
           "per-day: Sunday 01:00 has no window");
    expectEq(iso(GlassAlarm::previousSleepBedtime(
                     s, dt("2026-12-19T01:00"))),
             QStringLiteral("2026-12-19 00:30"),
             "per-day: previous bedtime is the custom one");
    expectEq(iso(GlassAlarm::bedtimeReminderDue(
                     s, dt("2026-12-19T00:10"))),
             QStringLiteral("2026-12-19 00:30"),
             "per-day: reminder follows custom bedtime");

    // Off override inside base days removes that wake.
    SleepSchedule noMon = sched("23:00", "07:00", "1,2,3,4,5");
    noMon.perDay.insert(1, {true, QTime(), QTime()});
    expectEq(iso(GlassAlarm::nextSleepWake(noMon, dt("2026-12-18T08:00"))),
             QStringLiteral("2026-12-22 07:00"),
             "per-day: Monday off skips to Tuesday");

    // Validation: bad custom pair, and every day off.
    SleepSchedule bad = s;
    bad.perDay.insert(7, {false, QTime(23, 0), QTime(23, 30)});
    expect(!GlassAlarm::validSleepSchedule(bad),
           "per-day: 30min custom pair rejected");
    SleepSchedule allOff = sched("23:00", "07:00", "");
    for (int d = 1; d <= 7; ++d)
        allOff.perDay.insert(d, {true, QTime(), QTime()});
    QString err;
    expect(!GlassAlarm::validSleepSchedule(allOff, &err)
               && err.contains(QStringLiteral("Every day is off")),
           "per-day: all days off rejected with reason");

    // Wake records group by wake time; primary keeps historic id.
    SleepSchedule grouped = s;
    grouped.perDay.insert(7, {false, QTime(0, 30), QTime(9, 0)});
    const auto groups = GlassAlarm::sleepWakeAlarms(grouped);
    expect(groups.size() == 2
               && groups[0].id == QStringLiteral("sleep-wake")
               && groups[0].time == QTime(7, 0)
               && groups[0].days == QStringLiteral("1,2,3,4,5")
               && groups[1].id == QStringLiteral("sleep-wake-6")
               && groups[1].time == QTime(9, 0)
               && groups[1].days == QStringLiteral("6,7"),
           "per-day: wake records grouped by time");
    const auto daily = GlassAlarm::sleepWakeAlarms(
        sched("23:00", "07:00", ""));
    expect(daily.size() == 1 && daily[0].days.isEmpty()
               && daily[0].id == QStringLiteral("sleep-wake"),
           "per-day: plain daily schedule is one record as before");

    // Settings JSON round-trip; malformed entries dropped, not armed.
    const QJsonObject json = GlassAlarm::sleepPerDayToJson(grouped);
    const auto back = GlassAlarm::sleepPerDayFromJson(json);
    expect(back == grouped.perDay, "per-day: JSON round-trip");
    const QJsonObject junk{
        {QStringLiteral("6"),
         QJsonObject{{QStringLiteral("off"), true}}},
        {QStringLiteral("9"),
         QJsonObject{{QStringLiteral("off"), true}}},
        {QStringLiteral("3"),
         QJsonObject{{QStringLiteral("bedtime"), QStringLiteral("x")},
                     {QStringLiteral("wakeTime"),
                      QStringLiteral("07:00")}}}};
    const auto cleaned = GlassAlarm::sleepPerDayFromJson(junk);
    expect(cleaned.size() == 1 && cleaned.value(6).off,
           "per-day: malformed JSON entries dropped");
}

static QVariantMap managedRow(const ClockBackend& backend,
                              const QString& id) {
    for (const QVariant& v : backend.alarms())
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap();
    return {};
}
static int managedCount(const ClockBackend& backend) {
    int n = 0;
    for (const QVariant& v : backend.alarms())
        if (GlassAlarm::isSleepWakeAlarmId(
                v.toMap().value(QStringLiteral("id")).toString()))
            ++n;
    return n;
}

static void perDayBackendTests() {
    {
        ClockBackend backend;
        backend.saveSleepSchedule(true, QStringLiteral("23:00"),
                                  QStringLiteral("07:00"),
                                  QStringLiteral("1,2,3,4,5"));
        backend.saveSleepDay(6, QStringLiteral("custom"),
                             QStringLiteral("00:30"),
                             QStringLiteral("09:00"));
        backend.saveSleepDay(7, QStringLiteral("custom"),
                             QStringLiteral("00:30"),
                             QStringLiteral("09:00"));
        expect(backend.error().isEmpty() && managedCount(backend) == 2,
               "per-day backend: weekend group row created");
        const QVariantMap weekend =
            managedRow(backend, QStringLiteral("sleep-wake-6"));
        expect(weekend.value(QStringLiteral("time")).toString()
                   == QStringLiteral("09:00")
               && weekend.value(QStringLiteral("days")).toString()
                      == QStringLiteral("6,7")
               && weekend.value(QStringLiteral("enabled")).toBool(),
               "per-day backend: weekend row armed 09:00 Sat+Sun");
        const QVariantList perDay = backend.sleepPerDay();
        expect(perDay.size() == 7
               && perDay[5].toMap().value(QStringLiteral("mode"))
                      .toString() == QStringLiteral("custom")
               && perDay[5].toMap().value(QStringLiteral("on")).toBool()
               && perDay[0].toMap().value(QStringLiteral("mode"))
                      .toString() == QStringLiteral("default"),
               "per-day backend: sleepPerDay modes reported");
        expect(backend.sleepSummary().contains(
                   QStringLiteral("Per-day times")),
               "per-day backend: summary says per-day");
        // Persisted + daemon loader sees the same overrides.
        expect(readSettings().value(QStringLiteral("sleepPerDay"))
                   .toObject().size() == 2,
               "per-day backend: persisted in settings.json");
        const SleepSchedule daemon = GlassAlarm::loadSleepSchedule();
        expect(daemon.perDay.size() == 2
               && iso(GlassAlarm::nextSleepWake(
                      daemon, dt("2026-12-18T08:00")))
                      == QStringLiteral("2026-12-19 09:00"),
               "per-day backend: daemon loader reads overrides");

        // Editing the weekend row retimes only the weekend days.
        backend.editAlarm(QStringLiteral("sleep-wake-6"),
                          QStringLiteral("08:30"), QStringLiteral("Ignored"),
                          QStringLiteral("6,7"));
        expect(backend.error().isEmpty()
               && backend.wakeTime() == QStringLiteral("07:00")
               && backend.sleepPerDay()[5].toMap()
                      .value(QStringLiteral("wakeTime")).toString()
                      == QStringLiteral("08:30"),
               "per-day backend: group row edit retimes its days only");
        backend.editAlarm(QStringLiteral("sleep-wake-6"),
                          QStringLiteral("08:30"), QString(),
                          QStringLiteral("6"));
        expect(!backend.error().isEmpty(),
               "per-day backend: group repeat edit refused to card");

        // Invalid custom pair changes nothing.
        backend.saveSleepDay(6, QStringLiteral("custom"),
                             QStringLiteral("23:00"),
                             QStringLiteral("23:30"));
        expect(!backend.error().isEmpty()
               && backend.sleepPerDay()[5].toMap()
                      .value(QStringLiteral("wakeTime")).toString()
                      == QStringLiteral("08:30"),
               "per-day backend: invalid custom rejected, kept old");

        // Toggling any group row toggles the whole schedule.
        backend.toggleAlarm(QStringLiteral("sleep-wake-6"));
        expect(!backend.sleepEnabled()
               && !managedRow(backend, QStringLiteral("sleep-wake"))
                       .value(QStringLiteral("enabled")).toBool()
               && !managedRow(backend, QStringLiteral("sleep-wake-6"))
                       .value(QStringLiteral("enabled")).toBool(),
               "per-day backend: group toggle off disables all rows");
        backend.toggleAlarm(GlassAlarm::sleepWakeAlarmId());
        expect(backend.sleepEnabled(), "per-day backend: toggle back on");

        // Saturday off, Sunday default: weekend group disappears.
        backend.saveSleepDay(6, QStringLiteral("off"), QString(),
                             QString());
        expect(managedRow(backend, QStringLiteral("sleep-wake-7"))
                   .value(QStringLiteral("days")).toString()
               == QStringLiteral("7"),
               "per-day backend: Sat off leaves Sunday group");
        backend.saveSleepDay(7, QStringLiteral("default"), QString(),
                             QString());
        expect(managedCount(backend) == 1,
               "per-day backend: cleared overrides remove group row");
    }
    {
        // Reload: overrides + rows survive, no duplicates. (Saturday
        // off is still stored from the block above.)
        ClockBackend backend;
        expect(backend.sleepEnabled() && managedCount(backend) == 1
               && backend.sleepPerDay()[5].toMap()
                      .value(QStringLiteral("mode")).toString()
                      == QStringLiteral("off"),
               "per-day backend: reload keeps Saturday off");
        // Last wake day cannot be switched off.
        backend.saveSleepSchedule(true, QStringLiteral("23:00"),
                                  QStringLiteral("07:00"),
                                  QStringLiteral("1"));
        backend.saveSleepDay(1, QStringLiteral("off"), QString(),
                             QString());
        expect(!backend.error().isEmpty()
               && backend.sleepPerDay()[0].toMap()
                      .value(QStringLiteral("on")).toBool(),
               "per-day backend: last wake day off refused");
        // Deleting a group row removes every managed row.
        backend.saveSleepDay(6, QStringLiteral("custom"),
                             QStringLiteral("00:30"),
                             QStringLiteral("09:00"));
        expect(managedCount(backend) == 2,
               "per-day backend: group row back for delete check");
        backend.removeAlarm(QStringLiteral("sleep-wake-6"));
        expect(!backend.sleepEnabled() && managedCount(backend) == 0,
               "per-day backend: group delete clears schedule rows");
    }
}

static void sleepFocusTests() {
    // Sleep Focus decision rules (shared Focus store driving).
    // Daily 23:00 -> 07:00; 2026-12-18 is a Friday.
    SleepSchedule s = sched("23:00", "07:00", "");
    s.focus = true;
    const QString window = QStringLiteral("2026-12-18T23:00:00");
    using GlassAlarm::sleepFocusDecision;
    auto decide = [&](const char* now, const QString& active,
                      const QString& owned, const QString& suppressed,
                      const QDateTime& overrideUntil = QDateTime()) {
        return sleepFocusDecision(s, dt(now), active, owned,
                                  suppressed, overrideUntil);
    };
    expect(!decide("2026-12-18T22:00", QString(), QString(), QString())
                .writeActiveMode,
           "focus: nothing before bedtime");
    const auto on = decide("2026-12-18T23:30", QString(), QString(),
                           QString());
    expect(on.writeActiveMode
               && on.activeMode == QStringLiteral("sleep")
               && on.writeOwnedWindow && on.ownedWindow == window,
           "focus: bedtime turns Sleep on and records ownership");
    const auto steady = decide("2026-12-18T23:45",
                               QStringLiteral("sleep"), window, QString());
    expect(!steady.writeActiveMode && !steady.writeOwnedWindow,
           "focus: already on (ours) is a no-op");
    const auto off = decide("2026-12-19T07:00",
                            QStringLiteral("sleep"), window, QString());
    expect(off.writeActiveMode && off.activeMode.isEmpty()
               && off.writeOwnedWindow && off.ownedWindow.isEmpty(),
           "focus: wake-up clears Sleep we turned on");
    const auto manual = decide("2026-12-19T08:00",
                               QStringLiteral("sleep"), QString(),
                               QString());
    expect(!manual.writeActiveMode,
           "focus: manual Sleep is never cleared or adopted");
    const auto other = decide("2026-12-18T23:30",
                              QStringLiteral("work"), QString(), QString());
    expect(!other.writeActiveMode && other.writeSuppressedWindow
               && other.suppressedWindow == window,
           "focus: another mode at bedtime wins, night suppressed");
    expect(!decide("2026-12-18T23:45", QString(), QString(), window)
                .writeActiveMode,
           "focus: suppressed night stays off after manual switch-off");
    const auto fought = decide("2026-12-18T23:45", QString(), window,
                               QString());
    expect(!fought.writeActiveMode && fought.writeSuppressedWindow
               && fought.writeOwnedWindow && fought.ownedWindow.isEmpty(),
           "focus: hand-turned-off Sleep is not re-enabled tonight");
    expect(!decide("2026-12-18T23:30", QString(), QString(), QString(),
                   dt("2026-12-18T23:45")).writeActiveMode,
           "focus: fresh manual Focus-off delays enabling");
    expect(decide("2026-12-18T23:46", QString(), QString(), QString(),
                  dt("2026-12-18T23:45")).writeActiveMode,
           "focus: enabling resumes after the manual override");
    SleepSchedule noFocus = s;
    noFocus.focus = false;
    const auto disabled = sleepFocusDecision(
        noFocus, dt("2026-12-18T23:30"), QStringLiteral("sleep"),
        window, QString(), QDateTime());
    expect(disabled.writeActiveMode && disabled.activeMode.isEmpty(),
           "focus: switching Sleep Focus off clears ours mid-window");
    SleepSchedule satOff = s;
    GlassAlarm::SleepDayOverride offDay;
    offDay.off = true;
    satOff.perDay.insert(6, offDay); // Saturday wake day off
    expect(!sleepFocusDecision(satOff, dt("2026-12-18T23:30"),
                               QString(), QString(), QString(),
                               QDateTime()).writeActiveMode,
           "focus: per-day off night never turns Sleep on");
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (qgetenv("GLASS_CLOCK_DATA_DIR").isEmpty()) {
        std::printf("GLASS_CLOCK_DATA_DIR must point at a temp dir\n");
        return 2;
    }
    pureTests();
    sleepFocusTests();
    perDayPureTests();
    backendTests();
    perDayBackendTests();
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
        // Sleep Focus toggle: default off (Focus is the user's
        // call), persisted, daemon loader reads the same field.
        expect(!backend.sleepFocus(), "focus: default off");
        backend.saveSleepFocus(true);
        expect(backend.sleepFocus()
                   && readSettings()
                          .value(QStringLiteral("sleepFocus")).toBool()
                   && GlassAlarm::loadSleepSchedule().focus,
               "focus: on persisted, daemon loader reads it");
        backend.saveSleepFocus(false);
        expect(!GlassAlarm::loadSleepSchedule().focus,
               "focus: off persisted, daemon loader reads it");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
