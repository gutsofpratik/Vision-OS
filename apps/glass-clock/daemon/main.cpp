// glass-alarmd -- background alarm daemon for Glass Clock.
//
// Reads the SAME alarms.json the Clock app writes (see ../src/alarmstore.h
// for the shared format/location), watches it for changes, and fires due
// alarms as org.freedesktop.Notifications desktop notifications with a
// Snooze action, plus alarm sound when a sound file actually exists.
//
// Behaviour contract (also in README.md):
//  * Repeat days and one-time ("never") alarms honoured; a one-time alarm
//    disables itself in alarms.json after firing, like the app does.
//  * Missed alarms: an occurrence up to GLASS_ALARMD_MISSED_WINDOW_MIN
//    (default 15) minutes late still fires, labelled missed -- this covers
//    daemon restart and suspend/resume. Older occurrences (up to 24 h,
//    and only ones after the daemon last ran / the alarm was armed) are
//    recorded as missed in alarmd-state.json and do NOT fire. On the
//    very first run there is no lastRun, so only a <=2-minute-old
//    occurrence fires; anything older is baselined silently rather than
//    ringing for an alarm set before the daemon existed.
//  * An alarm armed (added/edited/enabled) after today's occurrence does
//    not fire for that past occurrence (armedAt guard).
//  * Snooze: notification action (and the app's Snooze button) write
//    snooze.json {alarmId,label,fireAt}; the daemon fires it 9 min later.
//  * Sound: settings.json "alarmSoundFile", else $GLASS_ALARM_SOUND, else
//    the freedesktop alarm sound if installed; played via paplay/pw-play/
//    ffplay/aplay, whichever exists. No file or no player = logged no-op,
//    never faked.
//  * No session bus: scheduling continues and every fire is logged with
//    the honest delivery failure; nothing claims a notification was seen.
//  * Owns org.glassos.AlarmDaemon on the session bus (single instance;
//    the Clock UI checks ListNames -- no activation side effect -- to
//    show running/not-running). D-Bus activation + systemd user unit are
//    shipped alongside; packaging wires them at ISO time.
//  * Honest gaps: no RTC/suspend wake (the machine must be awake; a
//    suspended machine fires on resume within the missed window), no
//    timer/stopwatch handling (Clock-app only, still labelled there).
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QSocketNotifier>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <csignal>
#include <cstdio>
#include <unistd.h>

#include "alarmstore.h"

using namespace GlassAlarm;

namespace {
void logLine(const QString& msg) {
    std::fprintf(stdout, "[glass-alarmd %s] %s\n",
                 qPrintable(QDateTime::currentDateTime().toString(
                     QStringLiteral("yyyy-MM-dd HH:mm:ss"))),
                 qPrintable(msg));
    std::fflush(stdout);
}
QJsonObject loadJsonObject(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    return doc.isObject() ? doc.object() : QJsonObject{};
}
bool saveJsonObject(const QString& path, const QJsonObject& obj) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(obj).toJson());
    return f.commit();
}
int missedWindowMinutes() {
    bool ok = false;
    const int v = QString::fromLocal8Bit(
        qgetenv("GLASS_ALARMD_MISSED_WINDOW_MIN")).toInt(&ok);
    return ok && v >= 0 ? v : 15;
}
} // namespace

class AlarmDaemon : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.glassos.AlarmDaemon")
public:
    explicit AlarmDaemon(QObject* parent = nullptr) : QObject(parent) {
        m_missedWindowMin = missedWindowMinutes();
        loadState();
        m_firstRun = !m_lastRun.isValid();

        m_debounce.setSingleShot(true);
        m_debounce.setInterval(200);
        connect(&m_debounce, &QTimer::timeout, this, [this] {
            reload(QStringLiteral("file changed"));
        });
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, this,
                [this](const QString&) { m_debounce.start(); });
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
                [this](const QString&) { m_debounce.start(); });

        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, [this] { evaluate(false); });

        setupBus();
        reload(QStringLiteral("startup")); // evaluate suppressed while constructing
        m_constructing = false;
        evaluate(true);
    }

    // org.glassos.AlarmDaemon.Status() -> human-readable one-liner.
    Q_SCRIPTABLE QString Status() const {
        QString s = QStringLiteral("glass-alarmd running; %1 alarm(s), %2 enabled")
                        .arg(m_alarms.size()).arg(enabledCount());
        if (m_nextAt.isValid())
            s += QStringLiteral("; next %1 (%2)")
                     .arg(m_nextAt.toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                          m_nextWhat);
        else
            s += QStringLiteral("; no upcoming alarm");
        return s;
    }
    Q_SCRIPTABLE bool Ping() const { return true; }

private:
    int enabledCount() const {
        int n = 0;
        for (const Alarm& a : m_alarms) if (a.enabled && a.isValid()) ++n;
        return n;
    }

    void setupBus() {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            logLine(QStringLiteral(
                "no session bus: notifications cannot be delivered; "
                "scheduling continues and fires will be logged"));
            return;
        }
        if (!bus.registerObject(QStringLiteral("/org/glassos/AlarmDaemon"), this,
                                QDBusConnection::ExportScriptableSlots))
            logLine(QStringLiteral("warning: could not register D-Bus object"));
        if (!bus.registerService(QStringLiteral("org.glassos.AlarmDaemon"))) {
            logLine(QStringLiteral(
                "org.glassos.AlarmDaemon already owned -- another instance "
                "is running; exiting"));
            QTimer::singleShot(0, qApp, &QCoreApplication::quit);
            return;
        }
        // Notification action callbacks (Snooze / Dismiss).
        bus.connect(QStringLiteral("org.freedesktop.Notifications"),
                    QStringLiteral("/org/freedesktop/Notifications"),
                    QStringLiteral("org.freedesktop.Notifications"),
                    QStringLiteral("ActionInvoked"), this,
                    SLOT(onActionInvoked(uint, QString)));
        logLine(QStringLiteral("session bus connected; owns org.glassos.AlarmDaemon"));
    }

    void loadState() {
        const QJsonObject s = loadJsonObject(statePath());
        m_lastRun = QDateTime::fromString(
            s.value(QStringLiteral("lastRun")).toString(), Qt::ISODate);
        for (const QJsonValue& v : s.value(QStringLiteral("fired")).toArray())
            m_fired << v.toString();
        m_missed = s.value(QStringLiteral("missed")).toArray();
    }
    void saveState() {
        while (m_fired.size() > 200) m_fired.removeFirst();
        while (m_missed.size() > 100) m_missed.removeAt(0);
        QJsonArray fired;
        for (const QString& k : m_fired) fired << k;
        saveJsonObject(statePath(),
                       {{QStringLiteral("lastRun"),
                         QDateTime::currentDateTime().toString(Qt::ISODate)},
                        {QStringLiteral("fired"), fired},
                        {QStringLiteral("missed"), m_missed}});
    }
    bool alreadyMissed(const QString& key) const {
        for (const QJsonValue& v : m_missed)
            if (v.toObject().value(QStringLiteral("key")).toString() == key)
                return true;
        return false;
    }

    void watchPaths() {
        // Atomic saves replace the inode, dropping the file watch; watch
        // the directory too and re-add files after every reload.
        const QStringList want{alarmsPath(), snoozePath(), settingsPath(), dataDir()};
        for (const QString& p : want)
            if (!m_watcher.files().contains(p)
                && !m_watcher.directories().contains(p)
                && QFileInfo::exists(p))
                m_watcher.addPath(p);
    }

    void reload(const QString& why) {
        QDir().mkpath(dataDir());
        QList<Alarm> alarms;
        QString err;
        if (loadAlarms(alarmsPath(), alarms, &err)) {
            m_alarms = alarms;
        } else {
            // Keep the previous schedule; a corrupt file must not silently
            // cancel every alarm (the app moves corrupt files aside).
            logLine(QStringLiteral("reload (%1): %2 -- keeping previous %3 alarm(s)")
                        .arg(why, err).arg(m_alarms.size()));
        }
        m_snooze = loadJsonObject(snoozePath());
        watchPaths();
        logLine(QStringLiteral("reload (%1): %2 alarm(s), %3 enabled, file %4")
                    .arg(why).arg(m_alarms.size()).arg(enabledCount())
                    .arg(alarmsPath()));
        if (!m_constructing) evaluate(false);
    }

    // Core scheduling pass: fire anything due (incl. missed-window),
    // record older misses, then arm the timer for the next occurrence.
    // The timer is capped at 30 s so suspend/resume and clock changes
    // are re-evaluated promptly even if the target is far away.
    void evaluate(bool startup) {
        const QDateTime now = QDateTime::currentDateTime();
        bool stateDirty = false;

        // --- snooze ---
        const QDateTime snoozeAt = QDateTime::fromString(
            m_snooze.value(QStringLiteral("fireAt")).toString(), Qt::ISODate);
        if (snoozeAt.isValid() && snoozeAt <= now) {
            const QString key = QStringLiteral("snooze@")
                + snoozeAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            const QString label = m_snooze.value(QStringLiteral("label")).toString();
            const QString alarmId = m_snooze.value(QStringLiteral("alarmId")).toString();
            clearSnooze();
            if (now <= snoozeAt.addSecs(m_missedWindowMin * 60)
                && !m_fired.contains(key)) {
                m_fired << key;
                stateDirty = true;
                fire(alarmId, label.isEmpty() ? QStringLiteral("Alarm (snoozed)")
                                              : label + QStringLiteral(" (snoozed)"),
                     snoozeAt, snoozeAt < now.addSecs(-90));
            } else {
                logLine(QStringLiteral("snooze for %1 expired unfired (missed window passed)")
                            .arg(snoozeAt.toString(Qt::ISODate)));
            }
        }

        // --- alarms ---
        QStringList spentOneTime;
        for (const Alarm& a : m_alarms) {
            if (!a.enabled || !a.isValid()) continue;
            const QDateTime prev = previousOccurrence(a, now);
            if (!prev.isValid()) continue;
            const QString key = occurrenceKey(a.id, prev);
            if (m_fired.contains(key) || alreadyMissed(key)) continue;
            // Armed after this occurrence: it belongs to the next one.
            if (a.armedAt.isValid() && prev < a.armedAt) continue;

            const qint64 lateSecs = prev.secsTo(now);
            const bool withinWindow = lateSecs <= qint64(m_missedWindowMin) * 60;
            // First run: no lastRun to prove the daemon was expected to
            // ring, so only a just-missed occurrence fires (see header).
            const bool firstRunTooOld = startup && m_firstRun && lateSecs > 120;
            if (withinWindow && !firstRunTooOld) {
                m_fired << key;
                stateDirty = true;
                fire(a.id, a.label, prev, lateSecs > 90);
                if (a.days == QStringLiteral("never")) spentOneTime << a.id;
            } else if (lateSecs <= 24 * 3600
                       && ((m_lastRun.isValid() && prev > m_lastRun)
                           || (a.armedAt.isValid() && prev >= a.armedAt))) {
                m_missed << QJsonObject{
                    {QStringLiteral("key"), key},
                    {QStringLiteral("label"), a.label},
                    {QStringLiteral("at"), prev.toString(Qt::ISODate)},
                    {QStringLiteral("noticedAt"), now.toString(Qt::ISODate)}};
                stateDirty = true;
                logLine(QStringLiteral("missed alarm recorded (not fired, %1 min late): %2 %3")
                            .arg(lateSecs / 60)
                            .arg(prev.toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                                 a.label));
                if (a.days == QStringLiteral("never")) spentOneTime << a.id;
            }
        }
        for (const QString& id : spentOneTime) disableAlarm(id);
        if (stateDirty || startup) saveState();
        m_firstRun = false;

        // --- schedule next ---
        m_nextAt = QDateTime();
        m_nextWhat.clear();
        for (const Alarm& a : m_alarms) {
            const QDateTime when = nextOccurrence(a, now);
            if (when.isValid() && (!m_nextAt.isValid() || when < m_nextAt)) {
                m_nextAt = when;
                m_nextWhat = a.label.isEmpty() ? QStringLiteral("Alarm") : a.label;
            }
        }
        const QDateTime snoozeNext = QDateTime::fromString(
            m_snooze.value(QStringLiteral("fireAt")).toString(), Qt::ISODate);
        if (snoozeNext.isValid() && snoozeNext > now
            && (!m_nextAt.isValid() || snoozeNext < m_nextAt)) {
            m_nextAt = snoozeNext;
            m_nextWhat = QStringLiteral("snoozed alarm");
        }
        qint64 ms = 60000; // idle re-check
        if (m_nextAt.isValid()) {
            ms = qBound<qint64>(50, now.msecsTo(m_nextAt), qint64(30000));
            logLine(QStringLiteral("next alarm %1 (%2)")
                        .arg(m_nextAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                             m_nextWhat));
        } else {
            logLine(QStringLiteral("no upcoming alarm"));
        }
        m_timer.start(int(ms));
    }

    void disableAlarm(const QString& id) {
        // One-time alarm spent: flip enabled in the shared file (extra
        // fields preserved). The watcher reload that follows is harmless:
        // the fired/missed key is already in state.
        QList<Alarm> alarms;
        if (!loadAlarms(alarmsPath(), alarms)) return;
        bool changed = false;
        for (Alarm& a : alarms)
            if (a.id == id && a.enabled) { a.enabled = false; changed = true; }
