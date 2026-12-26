#pragma once
#include <QObject>
#include <QElapsedTimer>
#include <QProcess>
#include <QSet>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include "alarmstore.h"

// World clock uses real QTimeZone data; alarms/zones persist as JSON in
// the app data folder. The background daemon (glass-alarmd, ../daemon)
// reads the SAME alarms.json via the shared format in alarmstore.h and
// fires notifications when Clock is closed; the UI shows its real
// running/not-running state. While the daemon runs it owns firing, so
// dueAlarm() stays silent to avoid a double ring.
//
// Alarm record: {id, time "HH:mm", label, enabled, days, armedAt?}
//   days: comma list of weekday numbers, 1=Mon .. 7=Sun; "" = every
//   day; "never" = one-time (rings at the next occurrence, then the
//   alarm disables itself, like macOS Repeat: Never).
//   armedAt: ISO time of last add/edit/enable (daemon missed-alarm guard).
// Zone record on disk stays {id}; zoneDetails() decorates for display.
class ClockBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Clock)
    QML_SINGLETON
    Q_PROPERTY(QVariantList alarms READ alarms NOTIFY changed)
    Q_PROPERTY(QStringList zones READ zones NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Last custom timer duration, restored on launch (seconds, 0 = none).
    Q_PROPERTY(int lastTimerSeconds READ lastTimerSeconds NOTIFY changed)
    // Bundled tone name ("glass-dawn"/"glass-chime"/"glass-pulse") or
    // "none"; legacy display strings are normalised on load.
    Q_PROPERTY(QString timerSound READ timerSound NOTIFY changed)
    // Timer Recents: [{seconds, label}] newest first, capped
    // (src/timerrecents.* owns the rules; settings.json persists).
    Q_PROPERTY(QVariantList timerRecents READ timerRecents NOTIFY changed)
    // Persisted stopwatch {running, elapsedMs, anchorMs, lapStartMs,
    // laps} (src/stopwatchstate.* owns the rules); {} = reset/never
    // started. A running stopwatch keeps counting while Clock is
    // closed, anchored to wall-clock epoch ms.
    Q_PROPERTY(QVariantMap stopwatch READ stopwatch NOTIFY changed)
    // Persisted timer {running, finished, totalSeconds,
    // remainingMs, endAtMs, label} (src/timerstate.* owns the
    // rules); {} = no timer. A running timer keeps counting
    // while Clock is closed; one that expired meanwhile comes
    // back finished (reported on relaunch, not rung late).
    Q_PROPERTY(QVariantMap timer READ timer NOTIFY changed)
    // True when org.glassos.AlarmDaemon is present on the session bus
    // (checked via ListNames, which does not D-Bus-activate it).
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY changed)
    // Alarm sound: bundled tone name ("glass-dawn"/"glass-chime"/
    // "glass-pulse"/"none"), volume 0..100, wake-from-suspend toggle.
    // Persisted in settings.json; the daemon reads the same fields.
    Q_PROPERTY(QString alarmSound READ alarmSound NOTIFY changed)
    Q_PROPERTY(int alarmVolume READ alarmVolume NOTIFY changed)
    Q_PROPERTY(bool wakeFromSuspend READ wakeFromSuspend NOTIFY changed)
    // Human-readable RTC wake state from the daemon's state file
    // (programmed / not permitted / off); "" when nothing to report.
    Q_PROPERTY(QString wakeStatus READ wakeStatus NOTIFY changed)
    // [{label, at}] alarms the daemon recorded missed, until cleared.
    Q_PROPERTY(QVariantList missedAlarms READ missedAlarms NOTIFY changed)
    // Sleep Schedule: bedtime/wake "HH:mm", sleepDays = WAKE-UP days
    // CSV ("" = every day), plus optional per-day overrides
    // (sleepPerDay below). The wake side is managed alarm records
    // (ids "sleep-wake"/"sleep-wake-<day>", kind "sleep-wake", label
    // "Wake Up") in alarms.json, one per distinct wake time, so the
    // daemon rings them like any alarm; toggling/editing/deleting
    // those rows in the list drives the schedule, never a divergent
    // copy.
    Q_PROPERTY(bool sleepEnabled READ sleepEnabled NOTIFY changed)
    Q_PROPERTY(QString bedtime READ bedtime NOTIFY changed)
    Q_PROPERTY(QString wakeTime READ wakeTime NOTIFY changed)
    Q_PROPERTY(QString sleepDays READ sleepDays NOTIFY changed)
    // Per-day schedule, Mon..Sun: [{day 1..7, mode
    // "default"|"custom"|"off", on, bedtime, wakeTime}] where the
    // times are the effective pair (the base pair for default/off,
    // so the editor can seed custom fields from them).
    Q_PROPERTY(QVariantList sleepPerDay READ sleepPerDay NOTIFY changed)
    // "8 hr in bed · Bedtime 23:00 tonight · Wake Up 07:00 tomorrow",
    // or the same duration with "Wake alarm off" when disabled.
    Q_PROPERTY(QString sleepSummary READ sleepSummary NOTIFY changed)
    // Bedtime reminder: daemon notifies 30 min before bedtime
    // (sleepReminder in settings.json, default on).
    Q_PROPERTY(bool sleepReminder READ sleepReminder NOTIFY changed)
    // Sleep Focus: daemon turns the shared Focus mode "sleep" on
    // at bedtime and clears it at wake-up (sleepFocus in
    // settings.json, default off; manual Focus always wins --
    // see sleepFocusDecision in alarmstore.h).
    Q_PROPERTY(bool sleepFocus READ sleepFocus NOTIFY changed)
public:
    explicit ClockBackend(QObject* parent = nullptr);
    QVariantList alarms() const { return m_alarms; }
    QStringList zones() const { return m_zones; }
    QString error() const { return m_error; }
    int lastTimerSeconds() const { return m_lastTimerSeconds; }
    QString timerSound() const { return m_timerSound; }
    QVariantList timerRecents() const { return m_timerRecents; }
    QVariantMap stopwatch() const { return m_stopwatch; }
    QVariantMap timer() const { return m_timer; }
    bool daemonRunning() const { return m_daemonRunning; }
    QString alarmSound() const { return m_alarmSound; }
    int alarmVolume() const { return m_alarmVolume; }
    bool wakeFromSuspend() const { return m_wakeFromSuspend; }
    QString wakeStatus() const { return m_wakeStatus; }
    QVariantList missedAlarms() const { return m_missedAlarms; }
    bool sleepEnabled() const { return m_sleepEnabled; }
    QString bedtime() const { return m_bedtime; }
    QString wakeTime() const { return m_wakeTime; }
    QString sleepDays() const { return m_sleepDays; }
    QVariantList sleepPerDay() const;
    QString sleepSummary() const;
    bool sleepReminder() const { return m_sleepReminder; }
    bool sleepFocus() const { return m_sleepFocus; }
    Q_INVOKABLE void saveSleepReminder(bool on);
    Q_INVOKABLE void saveSleepFocus(bool on);
    // Validate + persist the schedule and sync the managed wake
    // alarm. Invalid input sets error and changes nothing.
    Q_INVOKABLE void saveSleepSchedule(bool enabled, const QString& bedtime,
                                       const QString& wakeTime,
                                       const QString& daysCsv);
    // Per-day override for one wake day (1=Mon..7=Sun): mode
    // "default" clears the override, "off" never wakes that day,
    // "custom" uses the given bedtime/wake pair (validated like the
    // base pair; the last remaining wake day cannot be switched
    // off). Invalid input sets error and changes nothing.
    Q_INVOKABLE void saveSleepDay(int day, const QString& mode,
                                  const QString& bedtime,
                                  const QString& wakeTime);
    // Also refreshes missedAlarms/wakeStatus from the daemon state file.
    Q_INVOKABLE void refreshDaemonStatus();
    Q_INVOKABLE void saveAlarmSound(const QString& name);
    Q_INVOKABLE void saveAlarmVolume(int volume);
    Q_INVOKABLE void saveWakeFromSuspend(bool on);
    Q_INVOKABLE void previewAlarmSound();
    Q_INVOKABLE void clearMissedAlarms();

    Q_INVOKABLE QString localTime() const;        // HH:mm:ss
    Q_INVOKABLE QString localDate() const;        // Wednesday, 18 December 2026
    Q_INVOKABLE QString localZoneName() const;    // e.g. Asia/Kolkata
    // Same row shape as zoneDetails() for the local zone
    // (abbrev/dst/nextChange for the local-city row).
    Q_INVOKABLE QVariantMap localZoneDetails() const;
    Q_INVOKABLE QString timeInZone(const QString& zoneId) const;
    // [{id, city, region, time "HH:mm", day "Today|Tomorrow|Yesterday",
    //   offset "+05:30", diff "5h 30m ahead of you"|"same time as you",
    //   abbrev "EST"|"EDT"|..., dst bool,
    //   nextChange "Clocks go forward 1h · Sun 8 Mar"|""}]
    // (src/worldclock.* owns the row rules, incl. DST.)
    Q_INVOKABLE QVariantList zoneDetails() const;
    // Meeting-time converter: the typed wall time ("yyyy-MM-dd"
    // + "HH:mm") in sourceZoneId (the local zone or a saved
    // city -- anything else is refused), stated for the local
    // zone and every saved city. {ok, error, note, rows} from
    // WorldClock::meetingTimes; a spring-forward gap time is
    // refused, a fall-back overlap converts the first
    // occurrence and notes it.
    Q_INVOKABLE QVariantMap meetingTimes(const QString& date,
                                         const QString& time,
                                         const QString& sourceZoneId) const;
    // City/zone search over the real tz database, best matches first,
    // capped at 24. Rows: {id, city, region, time, added}.
    Q_INVOKABLE QVariantList searchZones(const QString& query) const;
    Q_INVOKABLE void addZone(const QString& zoneId);
    Q_INVOKABLE void removeZone(const QString& zoneId);

    Q_INVOKABLE void addAlarm(const QString& time, const QString& label,
                              const QString& daysCsv);
    Q_INVOKABLE void editAlarm(const QString& id, const QString& time,
                               const QString& label, const QString& daysCsv);
    Q_INVOKABLE void toggleAlarm(const QString& id);
    Q_INVOKABLE void removeAlarm(const QString& id);
    // "07:30 tomorrow · Wake up" for the soonest enabled alarm, "" if none.
    Q_INVOKABLE QString nextAlarm() const;
    // Returns the label of an alarm due this minute (repeat days honoured,
    // once per minute per alarm), "" otherwise. Also fires a snooze.
    Q_INVOKABLE QString dueAlarm();
    Q_INVOKABLE void snoozeLastAlarm();   // re-fire the last alarm in 9 min
    // Alarm ring (in-app path, daemon absent): repeating alarm tone
    // until stopAlarmSound() or the 60 s cap. dueAlarm() starts it
    // itself so a fired alarm is never a silent banner.
    Q_INVOKABLE void playAlarmSound();
    Q_INVOKABLE void stopAlarmSound();
    // Monotonic ms since backend start (QElapsedTimer): stopwatch /
    // timer measure against this in-session so wall-clock changes
    // (NTP, manual set) cannot skew them. Wall anchors are still
    // persisted for relaunch.
    Q_INVOKABLE double monotonicMs() const {
        return double(m_monotonic.elapsed()); }
    Q_INVOKABLE void saveTimerSeconds(int seconds);
    // A timer was started: remember duration + label as a recent
    // (also updates lastTimerSeconds). Remove/clear are explicit.
    Q_INVOKABLE void recordTimerUse(int seconds, const QString& label);
    Q_INVOKABLE void removeTimerRecent(int seconds, const QString& label);
    Q_INVOKABLE void clearTimerRecents();
    // Stopwatch changed (start/pause/lap/reset): persist it. A reset
    // (not running, zero elapsed, no laps) clears the stored state.
    Q_INVOKABLE void saveStopwatch(bool running, double elapsedMs,
                                   double anchorMs, double lapStartMs,
                                   const QVariantList& laps);
    // Timer changed (start/pause/cancel/finish/edit): persist
    // it. totalSeconds <= 0 clears the stored state.
    Q_INVOKABLE void saveTimer(bool running, bool finished,
                               int totalSeconds, double remainingMs,
                               double endAtMs, const QString& label);
    Q_INVOKABLE void saveTimerSound(const QString& sound);
    // Timer finished: ring the selected tone, repeating until
    // stopTimerSound() or a 60 s cap (banner stays either way).
    // Silent by design when the tone is "none" or volume is 0; a
    // missing tone file/player is reported via error, never faked.
    Q_INVOKABLE void playTimerSound();
    // One play of the selected tone (sound-picker preview).
    Q_INVOKABLE void previewTimerSound();
    Q_INVOKABLE void stopTimerSound();
    // QA hook: GLASS_CLOCK_STATE env (world|alarms|sleep|stopwatch|
    // timer|alarm-new) for screenshot states; batch586: armed
    // only offscreen + GLASS_SCREENSHOT, empty in production.
    Q_INVOKABLE QString initialState() const;
signals:
    void changed();
private:
    void persist();
    void publishMenuBar(); // clock/menuBar* in the shared store
    // Reconcile the managed wake records with the schedule (one per
    // distinct wake time; created only when enabling, existing rows
    // kept disabled when the schedule is switched off, stale groups
    // removed). Caller persists.
    void syncSleepAlarm();
    // On load, the alarm record is what the daemon will ring, so it
    // wins over settings if the two drifted (manual toggle/edit of
    // the Wake Up row while Clock was closed, deleted row, ...).
    void reconcileSleepAlarm();
    void refreshDaemonState();
    void startTone(bool repeat, const QString& soundName,
                   const QString& soundFile);
    void startTimerTone(bool repeat);
    void killTimerProc();
    bool validAlarmTime(const QString& time);
    QVariantList m_alarms;
    QStringList m_zones;
    QString m_error;
    QSet<QString> m_firedKeys; // "id@yyyy-MM-dd HH:mm" fired this session
    QElapsedTimer m_monotonic;
    QString m_lastFiredId;
    QString m_snoozeAt;        // "yyyy-MM-dd HH:mm", "" = no snooze pending
    bool m_daemonRunning = false;
    QString m_snoozeLabel;
    int m_lastTimerSeconds = 0;
    QVariantList m_timerRecents;
    QVariantMap m_stopwatch;
    QVariantMap m_timer;
    QString m_timerSound = QStringLiteral("glass-dawn");
    QString m_alarmSound = QStringLiteral("glass-dawn");
    int m_alarmVolume = 80;
    bool m_wakeFromSuspend = true;
    QString m_wakeStatus;
    QVariantList m_missedAlarms;
    bool m_sleepEnabled = false;
    QString m_bedtime = QStringLiteral("23:00");
    QString m_wakeTime = QStringLiteral("07:00");
    QString m_sleepDays = QStringLiteral("1,2,3,4,5");
    QMap<int, GlassAlarm::SleepDayOverride> m_sleepPerDay;
    bool m_sleepReminder = true;
    bool m_sleepFocus = false;
    // settings.json fields this backend does not own (e.g.
    // alarmSoundFile) -- preserved verbatim on every persist instead
    // of being silently dropped, as before.
    QVariantMap m_settingsExtra;
    QProcess* m_previewProc = nullptr;
    QProcess* m_timerProc = nullptr;
    qint64 m_timerRingUntilMs = 0; // repeat deadline, 0 = not ringing
};
