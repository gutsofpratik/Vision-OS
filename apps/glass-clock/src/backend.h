#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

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
    Q_PROPERTY(QString timerSound READ timerSound NOTIFY changed)
    // True when org.glassos.AlarmDaemon is present on the session bus
    // (checked via ListNames, which does not D-Bus-activate it).
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY changed)
public:
    explicit ClockBackend(QObject* parent = nullptr);
    QVariantList alarms() const { return m_alarms; }
    QStringList zones() const { return m_zones; }
    QString error() const { return m_error; }
    int lastTimerSeconds() const { return m_lastTimerSeconds; }
    QString timerSound() const { return m_timerSound; }
    bool daemonRunning() const { return m_daemonRunning; }
    Q_INVOKABLE void refreshDaemonStatus();

    Q_INVOKABLE QString localTime() const;        // HH:mm:ss
    Q_INVOKABLE QString localDate() const;        // Wednesday, 18 December 2026
    Q_INVOKABLE QString localZoneName() const;    // e.g. Asia/Kolkata
    Q_INVOKABLE QString timeInZone(const QString& zoneId) const;
    // [{id, city, region, time "HH:mm", day "Today|Tomorrow|Yesterday",
    //   offset "+05:30", diff "5h 30m ahead of you"|"same time as you"}]
    Q_INVOKABLE QVariantList zoneDetails() const;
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
    Q_INVOKABLE void saveTimerSeconds(int seconds);
    Q_INVOKABLE void saveTimerSound(const QString& sound);
    // QA hook: GLASS_CLOCK_STATE env (world|alarms|stopwatch|timer|
    // alarm-new) for screenshot states; empty normally.
    Q_INVOKABLE QString initialState() const;
signals:
    void changed();
private:
    void persist();
    bool validAlarmTime(const QString& time);
    QVariantList m_alarms;
    QStringList m_zones;
    QString m_error;
    QString m_lastFiredKey;    // "id@yyyy-MM-dd HH:mm" of the last firing
    QString m_lastFiredId;
    QString m_snoozeAt;        // "yyyy-MM-dd HH:mm", "" = no snooze pending
    bool m_daemonRunning = false;
    QString m_snoozeLabel;
    int m_lastTimerSeconds = 0;
    QString m_timerSound = QStringLiteral("Radial (Default)");
};
