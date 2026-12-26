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
//    Snooze and Dismiss both stop the ringing sound at once.
//  * Missed alarms recorded as too-late-to-fire also raise a one-time
//    "Missed alarm" notification and are listed in Clock until cleared
//    (clearing tombstones the occurrence key, it never re-records).
//  * Sound: bundled original tones (glass-dawn/chime/pulse, synthesised
//    in ../sounds) selected by settings.json "alarmSound", custom
//    "alarmSoundFile" wins, $GLASS_ALARM_SOUND overrides for tests;
//    "alarmVolume" 0..100 applied per player. The tone repeats until
//    Snooze/Dismiss, capped at GLASS_ALARMD_RING_SECONDS (default 300).
//    No file or no player = logged no-op, never faked; a player
//    that cannot start (FailedToStart, no finished()) likewise
//    logs and clears the ring state instead of fake-ringing.
//  * RTC wake: for the next alarm (minus 60 s) the daemon tries, in
//    order, writing /sys/class/rtc/rtc0/wakealarm directly (never
//    stomping an earlier/foreign wake alarm), `rtcwake -m no`, and a
//    transient systemd user timer with WakeSystem=true whose service
//    runs `glass-alarmd --wake-ping` (restarts the daemon if it died).
//    Privilege limit, honestly: wakealarm and /dev/rtc are root-owned
//    on a stock system and a user-manager WakeSystem timer needs the
//    same write, so without packaging help (udev rule / polkit system
//    helper -- see README) every route can fail with EPERM. Failures
//    are logged, kept in alarmd-state.json "rtc" and shown in Clock;
//    the fallback remains firing on resume within the missed window.
//    A programmed wakealarm is left in place on daemon shutdown (that
//    is the point); disabling the alarm or wakeFromSuspend clears it.
//  * No session bus: scheduling continues and every fire is logged with
//    the honest delivery failure; nothing claims a notification was seen.
//  * Owns org.glassos.AlarmDaemon on the session bus (single instance;
//    the Clock UI checks ListNames -- no activation side effect -- to
//    show running/not-running). D-Bus activation + systemd user unit are
//    shipped alongside; packaging wires them at ISO time.
//  * Timer: the persisted countdown in settings.json ("timer",
//    src/timerstate.* in the app) rings here too -- notification
//    (Dismiss only) plus the timer tone for up to 60 s, even while
//    Clock is closed; the app stays silent while the daemon runs
//    so it never rings twice. Same missed rules as alarms: up to
//    the missed window late still rings, older is logged and left
//    for Clock to report on relaunch, first run baselines >2 min.
//    A running timer also arms the RTC wake like an alarm.
//  * Sleep Focus (settings.json sleepFocus, default off): at
//    bedtime the daemon writes the shared Focus store
//    (GlassOS/glass-ui.conf focus/activeMode = "sleep") the shell
//    already honours, and clears it at wake-up -- only a Sleep
//    Focus it turned on itself; a manual Focus mode, or turning
//    Sleep off by hand mid-window, always wins for that night
//    (rules: sleepFocusDecision in ../src/alarmstore.h).
//  * Honest gaps: RTC wake depends on the permissions above and on
//    firmware honouring wakealarm (suspend-to-RAM/disk; a fully powered
//    off machine only wakes if firmware RTC wake is enabled). No
//    stopwatch handling (Clock-app only, still labelled there).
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
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <csignal>
#include <cstdio>
#include <unistd.h>

#include "alarmstore.h"
#include "menubarstate.h"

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
// Timing/RTC-disable env hooks are test-only (security
// batch696): honoured unconditionally, a leaked session or
// user-manager environment could resurrect ancient alarms
// (huge missed window), suppress missed ones (0), ring for
// ~forever or 1 s, or disable wake-from-suspend outright
// (GLASS_ALARMD_RTC=off / helper =off) in this long-lived
// daemon. They apply only under the explicit harness opt-in
// the daemon tests already set; production always uses the
// built-in defaults / enabled RTC routes.
bool alarmdHarness() {
    return qEnvironmentVariable("GLASS_CLOCK_TEST_HARNESS")
        == QStringLiteral("1");
}
int missedWindowMinutes() {
    if (!alarmdHarness()) return 15;
    bool ok = false;
    const int v = QString::fromLocal8Bit(
        qgetenv("GLASS_ALARMD_MISSED_WINDOW_MIN")).toInt(&ok);
    return ok && v >= 0 ? v : 15;
}
int ringCapSeconds() {
    if (!alarmdHarness()) return 300;
    bool ok = false;
    const int v = QString::fromLocal8Bit(
        qgetenv("GLASS_ALARMD_RING_SECONDS")).toInt(&ok);
    return ok && v > 0 ? v : 300;
}
// Helper binary (systemctl/systemd-run/rtcwake): never
// PATH-resolved (security batch53, alarmstore.h). "off" disables
// the route; an env override path is honoured only when it is a
// trusted-dir binary, or a canonical temp fake under explicit
// GLASS_CLOCK_TEST_HARNESS=1 -- any other override (home shadow,
// /tmp symlink to one) is ignored and the trusted fallback runs,
// so RTC programming is never faked by a shadow.
QString helperBinary(const char* envName, const QString& fallbackName) {
    const QString env = QString::fromLocal8Bit(qgetenv(envName));
    // "off" disables a wake route: harness-only (batch696).
    if (env == QStringLiteral("off") && alarmdHarness()) return {};
    if (!env.isEmpty()) {
        const QString canon = QFileInfo(env).canonicalFilePath();
        if (!canon.isEmpty() && QFileInfo(canon).isExecutable()
            && (clockExeIsTrusted(canon)
                || (qEnvironmentVariable("GLASS_CLOCK_TEST_HARNESS")
                        == QStringLiteral("1")
                    && clockExeIsHarnessFake(canon))))
            return canon;
    }
    return trustedClockTool(fallbackName);
}
struct HelperResult { bool ok = false; QString detail; };
HelperResult runHelper(const QString& program, const QStringList& args,
                       int timeoutMs = 5000) {
    QProcess p;
    p.setProcessEnvironment(scrubbedClockEnvironment());
    p.start(program, args);
    if (!p.waitForStarted(timeoutMs))
        return {false, QStringLiteral("could not start %1").arg(program)};
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        return {false, QStringLiteral("%1 timed out").arg(program)};
    }
    const QString err = QString::fromUtf8(p.readAllStandardError()).trimmed();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return {false, QStringLiteral("%1 exited %2%3")
                           .arg(program).arg(p.exitCode())
                           .arg(err.isEmpty() ? QString()
                                              : QStringLiteral(": ") + err.left(200))};
    return {true, {}};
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
            s += QStringLiteral("; nothing upcoming");
        if (const QDateTime remindAt = nextBedtimeReminder(
                m_sleep, QDateTime::currentDateTime());
            remindAt.isValid())
            s += QStringLiteral("; bedtime reminder %1")
                     .arg(remindAt.toString(
                         QStringLiteral("yyyy-MM-dd HH:mm")));
        if (m_sleep.enabled && m_sleep.focus)
            s += inSleepWindow(m_sleep, QDateTime::currentDateTime())
                ? QStringLiteral("; Sleep Focus window now")
                : QStringLiteral("; Sleep Focus at bedtime");
        if (m_rtcProgrammedFor.isValid())
            s += QStringLiteral("; wake-from-suspend programmed for %1 via %2")
                     .arg(m_rtcProgrammedFor.toString(
                              QStringLiteral("yyyy-MM-dd HH:mm")),
                          m_rtcRoutes.join(QStringLiteral("+")));
        else if (m_nextAt.isValid() && !m_rtcError.isEmpty())
            s += QStringLiteral("; wake-from-suspend NOT programmed (%1)")
                     .arg(m_rtcError);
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
            QTimer::singleShot(0, qApp, [] { qApp->exit(75); }); // EX_TEMPFAIL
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
        for (const QJsonValue& v :
             s.value(QStringLiteral("missedDismissed")).toArray())
            m_missedDismissed << v.toString();
        // Remember a wakealarm we programmed before a restart so the
        // no-stomp rule still recognises it as ours.
        const QJsonObject rtc = s.value(QStringLiteral("rtc")).toObject();
        m_ourWakealarm = qint64(rtc.value(QStringLiteral("wakealarmEpoch"))
                                    .toDouble());
    }
    void saveState() {
        // Clock may have cleared the missed list since our last save:
        // adopt its tombstones and drop cleared entries instead of
        // resurrecting them from memory.
        const QJsonObject disk = loadJsonObject(statePath());
        for (const QJsonValue& v :
             disk.value(QStringLiteral("missedDismissed")).toArray())
            if (!m_missedDismissed.contains(v.toString()))
                m_missedDismissed << v.toString();
        if (!m_missedDismissed.isEmpty()) {
            QJsonArray kept;
            for (const QJsonValue& v : m_missed)
                if (!m_missedDismissed.contains(
                        v.toObject().value(QStringLiteral("key")).toString()))
                    kept << v;
            m_missed = kept;
        }
        while (m_fired.size() > 200) m_fired.removeFirst();
        while (m_missed.size() > 100) m_missed.removeAt(0);
        while (m_missedDismissed.size() > 200) m_missedDismissed.removeFirst();
        QJsonArray fired, dismissed;
        for (const QString& k : m_fired) fired << k;
        for (const QString& k : m_missedDismissed) dismissed << k;
        QJsonObject rtc{
            {QStringLiteral("programmed"), m_rtcProgrammedFor.isValid()},
            {QStringLiteral("routes"),
             QJsonArray::fromStringList(m_rtcRoutes)},
            {QStringLiteral("error"), m_rtcError},
            {QStringLiteral("wakealarmEpoch"), double(m_ourWakealarm)},
            {QStringLiteral("updatedAt"),
             QDateTime::currentDateTime().toString(Qt::ISODate)}};
        if (m_rtcProgrammedFor.isValid())
            rtc[QStringLiteral("for")] =
                m_rtcProgrammedFor.toString(Qt::ISODate);
        saveJsonObject(statePath(),
                       {{QStringLiteral("lastRun"),
                         QDateTime::currentDateTime().toString(Qt::ISODate)},
                        {QStringLiteral("fired"), fired},
                        {QStringLiteral("missed"), m_missed},
                        {QStringLiteral("missedDismissed"), dismissed},
                        {QStringLiteral("rtc"), rtc}});
    }
    bool alreadyMissed(const QString& key) const {
        if (m_missedDismissed.contains(key)) return true;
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
        m_settings = loadAlarmSettings();
        m_sleep = loadSleepSchedule();
        m_persistedTimer = loadPersistedTimer();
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
        const bool firstRun = startup && m_firstRun;
        bool stateDirty = false;
        // Misses recorded in this pass get a one-time notification
        // (suppressed on the very first run: baselining, not news).
        QList<QPair<QString, QDateTime>> newlyMissed; // label, occurrence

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
            } else if (!m_fired.contains(key) && !alreadyMissed(key)) {
                logLine(QStringLiteral("snooze for %1 expired unfired (missed window passed)")
                            .arg(snoozeAt.toString(Qt::ISODate)));
                m_missed << QJsonObject{
                    {QStringLiteral("key"), key},
                    {QStringLiteral("label"),
                     label.isEmpty() ? QStringLiteral("Alarm (snoozed)") : label},
                    {QStringLiteral("at"), snoozeAt.toString(Qt::ISODate)},
                    {QStringLiteral("noticedAt"), now.toString(Qt::ISODate)}};
                stateDirty = true;
                newlyMissed << qMakePair(label, snoozeAt);
            }
        }

        // --- countdown timer (settings.json "timer") ---
        if (m_persistedTimer.running) {
            const QDateTime endAt =
                QDateTime::fromMSecsSinceEpoch(m_persistedTimer.endAtMs);
            if (endAt <= now) {
                const QString key = QStringLiteral("timer@")
                    + QString::number(m_persistedTimer.endAtMs);
                if (!m_fired.contains(key)) {
                    m_fired << key; // once, whatever the outcome
                    stateDirty = true;
                    const qint64 lateSecs = endAt.secsTo(now);
                    if (lateSecs <= qint64(m_missedWindowMin) * 60
                            && !(startup && m_firstRun && lateSecs > 120)) {
                        fireTimer(endAt, lateSecs > 90);
                    } else {
                        // Too late to ring (or first-run baseline):
                        // Clock reports it finished on relaunch.
                        logLine(QStringLiteral(
                            "timer ended %1 (%2 s ago) -- not rung "
                            "(%3); Clock reports it on relaunch")
                            .arg(endAt.toString(Qt::ISODate))
                            .arg(lateSecs)
                            .arg(startup && m_firstRun
                                     ? QStringLiteral("first run")
                                     : QStringLiteral("missed window passed")));
                    }
                }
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
                newlyMissed << qMakePair(a.label, prev);
                logLine(QStringLiteral("missed alarm recorded (not fired, %1 min late): %2 %3")
                            .arg(lateSecs / 60)
                            .arg(prev.toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                                 a.label));
                if (a.days == QStringLiteral("never")) spentOneTime << a.id;
            }
        }
        // --- bedtime reminder (Sleep Schedule) ---
        // Once per night, lead minutes before bedtime, notification
        // only. The fired-key ledger is the same one alarms use, so
        // a daemon restart inside the window never repeats it.
        if (const QDateTime bed = bedtimeReminderDue(m_sleep, now);
            bed.isValid()) {
            const QString key = occurrenceKey(
                QStringLiteral("bedtime"), bed);
            if (!m_fired.contains(key)) {
                m_fired << key;
                stateDirty = true;
                notifyBedtime(bed);
            }
        }
        applySleepFocus(now);
        publishMenuBar(now);
        for (const QString& id : spentOneTime) disableAlarm(id);
        if (stateDirty || startup) saveState();
        m_firstRun = false;
        if (!firstRun)
            for (const auto& miss : newlyMissed)
                notifyMissed(miss.first, miss.second);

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
        if (m_persistedTimer.running) {
            const QDateTime timerEnd =
                QDateTime::fromMSecsSinceEpoch(m_persistedTimer.endAtMs);
            if (timerEnd > now
                    && (!m_nextAt.isValid() || timerEnd < m_nextAt)) {
                m_nextAt = timerEnd;
                m_nextWhat = m_persistedTimer.label.isEmpty()
                    ? QStringLiteral("timer")
                    : QStringLiteral("timer: ") + m_persistedTimer.label;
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
        // The bedtime reminder arms the timer too, but never the
        // RTC: waking the machine to say "go to bed" is backwards.
        if (const QDateTime remindAt = nextBedtimeReminder(m_sleep, now);
            remindAt.isValid())
            ms = qMin(ms, qBound<qint64>(50, now.msecsTo(remindAt),
                                         qint64(30000)));
        // Sleep Focus transitions arm the timer the same way (the
        // 30 s cap already bounds lateness; this lands on the
        // bedtime/wake minute instead of up to a tick after it).
        if (m_sleep.enabled && m_sleep.focus) {
            for (const QDateTime edge : {nextSleepBedtime(m_sleep, now),
                                         nextSleepWake(m_sleep, now)})
                if (edge.isValid() && edge > now)
                    ms = qMin(ms, qBound<qint64>(50, now.msecsTo(edge),
                                                 qint64(30000)));
        }
        if (m_nextAt.isValid()) {
            ms = qMin(ms, qBound<qint64>(50, now.msecsTo(m_nextAt),
                                         qint64(30000)));
            logLine(QStringLiteral("next %2 at %1")
                        .arg(m_nextAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                             m_nextWhat));
        } else {
            logLine(QStringLiteral("nothing upcoming"));
        }
        m_timer.start(int(ms));
        programRtcWake(now);
    }

    // Drive the shared Focus store from the Sleep Schedule.
    // Reading/writing GlassOS/glass-ui.conf is the same store
    // Settings writes and the shell watches live, so banners
    // hold and the menu bar names Sleep with no shell change.
    void applySleepFocus(const QDateTime& now) {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        const SleepFocusDecision d = sleepFocusDecision(
            m_sleep, now,
            shared.value(QStringLiteral("focus/activeMode")).toString(),
            shared.value(QStringLiteral("focus/sleepClockOwnedWindow"))
                .toString(),
            shared.value(
                QStringLiteral("focus/sleepClockSuppressedWindow"))
                .toString(),
            QDateTime::fromString(
                shared.value(QStringLiteral("focus/manualOverrideUntil"))
                    .toString(),
                Qt::ISODate));
        if (!d.writeActiveMode && !d.writeOwnedWindow
                && !d.writeSuppressedWindow)
            return;
        if (d.writeActiveMode)
            shared.setValue(QStringLiteral("focus/activeMode"),
                            d.activeMode);
        if (d.writeOwnedWindow)
            shared.setValue(
                QStringLiteral("focus/sleepClockOwnedWindow"),
                d.ownedWindow);
        if (d.writeSuppressedWindow)
            shared.setValue(
                QStringLiteral("focus/sleepClockSuppressedWindow"),
                d.suppressedWindow);
        shared.sync();
        logLine(QStringLiteral("sleep focus: %1").arg(d.reason));
    }

    // Menu-bar presence while Clock is closed: republish the
    // stopwatch/timer snapshot from settings.json to the shared
    // glass-ui.conf store (clock/menuBar*, menubarstate.h) on
    // every evaluate. publish() suppresses no-change writes, so
    // the 30 s tick does not churn the store; the one write
    // that matters here is a timer reaching zero (finished)
    // with no app running. Anchors let the shell tick locally.
    void publishMenuBar(const QDateTime& now) {
        const MenuBarState::Snapshot snap = MenuBarState::snapshot(
            loadSettingsMap(QStringLiteral("stopwatch")),
            loadSettingsMap(QStringLiteral("timer")),
            now.toMSecsSinceEpoch());
        if (MenuBarState::publish(snap))
            logLine(QStringLiteral("menu bar: %1")
                        .arg(snap.visible
                                 ? snap.kind + QLatin1Char(' ')
                                       + snap.text
                                 : QStringLiteral("hidden")));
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
        if (changed && saveAlarms(alarmsPath(), alarms))
            logLine(QStringLiteral("one-time alarm %1 disabled after firing").arg(id));
        m_alarms = alarms;
    }

    void clearSnooze() {
        m_snooze = {};
        QFile::remove(snoozePath());
    }
    void writeSnooze(const QString& alarmId, const QString& label) {
        const QDateTime at = QDateTime::currentDateTime().addSecs(9 * 60);
        saveJsonObject(snoozePath(),
                       {{QStringLiteral("alarmId"), alarmId},
                        {QStringLiteral("label"), label},
                        {QStringLiteral("fireAt"), at.toString(Qt::ISODate)}});
        m_snooze = loadJsonObject(snoozePath());
        logLine(QStringLiteral("snoozed until %1").arg(at.toString(Qt::ISODate)));
        evaluate(false);
    }

    void fire(const QString& alarmId, const QString& label,
              const QDateTime& occurrence, bool missed) {
        const QString summary = label.isEmpty() ? QStringLiteral("Alarm") : label;
        const QString body = occurrence.toString(QStringLiteral("HH:mm"))
            + (missed ? QStringLiteral(" · missed alarm") : QString());
        logLine(QStringLiteral("FIRE %1 \"%2\" scheduled %3%4")
                    .arg(alarmId, summary,
                         occurrence.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                         missed ? QStringLiteral(" (missed, firing late)")
                                : QString()));
        notify(alarmId, summary, body, true);
        startRinging();
    }

    // Countdown finished: Dismiss-only notification (no snooze --
    // a timer is not an alarm) plus the timer tone, capped at
    // 60 s like the in-app ring.
    void fireTimer(const QDateTime& endAt, bool missed) {
        const QString summary = m_persistedTimer.label.isEmpty()
            ? QStringLiteral("Timer finished")
            : QStringLiteral("Timer finished · ") + m_persistedTimer.label;
        const QString body = endAt.toString(QStringLiteral("HH:mm"))
            + (missed ? QStringLiteral(" · timer ended while away")
                      : QString());
        logLine(QStringLiteral("FIRE timer ended %2%3: %1")
                    .arg(summary,
                         endAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                         missed ? QStringLiteral(" (missed, ringing late)")
                                : QString()));
        notify(QString(), summary, body, false);
        AlarmSettings timerSettings = m_settings;
        timerSettings.soundName = m_persistedTimer.soundName;
        timerSettings.soundFile.clear(); // timer tone, not alarm file
        startRinging(timerSettings, qMin(ringCapSeconds(), 60));
    }

    // One-time heads-up for an alarm recorded missed (too late to ring).
    void notifyMissed(const QString& label, const QDateTime& occurrence) {
        const QString summary = QStringLiteral("Missed alarm")
            + (label.isEmpty() ? QString() : QStringLiteral(": ") + label);
        const QString body = occurrence.toString(
            QStringLiteral("HH:mm · ddd d MMM"));
        logLine(QStringLiteral("missed alarm notification: %1 (%2)")
                    .arg(summary, body));
        notify(QString(), summary, body, false);
    }

    // Bedtime reminder: normal urgency, expires at bedtime, no
    // sound -- a nudge, not an alarm.
    void notifyBedtime(const QDateTime& bedtime) {
        const QString summary = QStringLiteral("Bedtime soon");
        const QString body = QStringLiteral(
            "Bedtime is %1. Wake Up %2.")
            .arg(bedtime.toString(QStringLiteral("HH:mm")),
                 m_sleep.wakeTime.toString(QStringLiteral("HH:mm")));
        logLine(QStringLiteral("bedtime reminder notification: %1 (%2)")
                    .arg(summary, body));
        notify(QString(), summary, body, false, false);
    }

    void notify(const QString& alarmId, const QString& summary,
                const QString& body, bool snoozeAction,
                bool critical = true) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            logLine(QStringLiteral(
                "notification NOT delivered: no session bus "
                "(org.freedesktop.Notifications unreachable)"));
            return;
        }
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("/org/freedesktop/Notifications"),
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("Notify"));
        QVariantMap hints;
        hints[QStringLiteral("urgency")] =
            QVariant::fromValue<uchar>(critical ? 2 : 1);
        hints[QStringLiteral("category")] = QStringLiteral("alarm");
        hints[QStringLiteral("desktop-entry")] = QStringLiteral("org.glassos.Clock");
        QStringList actions{QStringLiteral("dismiss"), QStringLiteral("Dismiss")};
        if (snoozeAction)
            actions = {QStringLiteral("snooze"), QStringLiteral("Snooze 9 min"),
                       QStringLiteral("dismiss"), QStringLiteral("Dismiss")};
        msg << QStringLiteral("Clock") << uint(0)
            << QStringLiteral("org.glassos.Clock") << summary << body
            << actions
            << hints
            << int(critical ? 0 : bedtimeReminderLeadMinutes() * 60000);
            // 0 = never expire; an alarm waits for the user. The
            // bedtime nudge expires instead of lingering.
        auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, watcher, alarmId, summary](QDBusPendingCallWatcher* w) {
                    QDBusPendingReply<uint> reply = *w;
                    if (reply.isError()) {
                        logLine(QStringLiteral(
                            "notification NOT delivered: %1 (%2)")
                            .arg(reply.error().name(), reply.error().message()));
                    } else {
                        m_notifications[reply.value()] = {alarmId, summary};
                        logLine(QStringLiteral("notification delivered, id %1")
                                    .arg(reply.value()));
                    }
                    w->deleteLater();
                });
    }

    // --- ringing sound -------------------------------------------------
    // Repeats the selected tone until Snooze/Dismiss, capped so an
    // unattended alarm does not ring forever.
    void startRinging() { startRinging(m_settings, ringCapSeconds()); }
    void startRinging(const AlarmSettings& settings, int capSeconds) {
        stopRinging(QStringLiteral("replaced by new alarm"));
        bool silent = false;
        const QString file = resolveAlarmSoundFile(settings, &silent);
        if (silent) {
            logLine(QStringLiteral("sound: silent (tone=none)"));
            return;
        }
        if (settings.volume <= 0) {
            logLine(QStringLiteral("sound: silent (alarmVolume=0)"));
            return;
        }
        if (file.isEmpty()) {
            logLine(QStringLiteral(
                "sound: no-op (no alarm sound file found -- bundled tones "
                "not installed and no alarmSoundFile/GLASS_ALARM_SOUND)"));
            return;
        }
        m_ringCommand = soundPlayerCommand(file, settings.volume);
        if (m_ringCommand.program.isEmpty()) {
            logLine(QStringLiteral(
                "sound: no-op (sound file %1 exists but no player found: "
                "paplay/pw-play/ffplay/aplay)").arg(file));
            return;
        }
        m_ringUntil = QDateTime::currentDateTime().addSecs(capSeconds);
        logLine(QStringLiteral("sound: ringing %1 via %2 at volume %3%4")
                    .arg(file, m_ringCommand.name).arg(settings.volume)
                    .arg(m_ringCommand.volumeApplied
                             ? QString()
                             : QStringLiteral(" (player has no volume flag; "
                                              "system volume applies)")));
        playRingOnce();
    }
    void playRingOnce() {
        // Re-resolve the player at each repeat like the first
        // ring: the stored path is never re-run on trust. If it
        // no longer resolves from a trusted dir, stop honestly
        // instead of ringing through a swapped shadow.
        const QString exe = trustedClockTool(m_ringCommand.name);
        if (exe.isEmpty()) {
            m_ringUntil = QDateTime();
            logLine(QStringLiteral(
                "sound: player %1 no longer resolves from a "
                "trusted directory; not ringing "
                "(notification still waiting)")
                        .arg(m_ringCommand.name));
            return;
        }
        auto* proc = new QProcess(this);
        proc->setProcessEnvironment(scrubbedClockEnvironment());
        m_ringProc = proc;
        // A player that vanishes / becomes unexecutable between
        // soundPlayerCommand resolve and start emits FailedToStart
        // and no finished(): clear the proc and the ring deadline
        // and say so, never leak it and pretend to ring (same race
        // as the Clock app's timer/preview players).
        connect(proc, &QProcess::errorOccurred, this,
                [this, proc](QProcess::ProcessError e) {
                    if (e != QProcess::FailedToStart || m_ringProc != proc)
                        return;
                    m_ringProc = nullptr;
                    m_ringUntil = QDateTime();
                    proc->deleteLater();
                    logLine(QStringLiteral(
                        "sound: player could not start (%1); not ringing "
                        "(notification still waiting)")
                                .arg(m_ringCommand.name));
                });
        connect(proc, &QProcess::finished, this,
                [this, proc](int code, QProcess::ExitStatus status) {
                    // A superseded ring (stopRinging killed it, a
                    // new alarm already replaced it) finishes
                    // late: it must not clear the new ring's
                    // deadline, log as its failure, or start a
                    // second overlapping ring.
                    if (m_ringProc != proc) {
                        proc->deleteLater();
                        return;
                    }
                    m_ringProc = nullptr;
                    proc->deleteLater();
                    if (!m_ringUntil.isValid()) return; // stopped on purpose
                    if (status != QProcess::NormalExit || code != 0) {
                        // A failing/crashing player would spin (and
                        // exit code is undefined on crash); ring
                        // once, log honestly, stop -- same as the
                        // Clock app players (batch55).
                        logLine(status != QProcess::NormalExit
                            ? QStringLiteral(
                                  "sound: player crashed, not repeating "
                                  "(notification still waiting)")
                            : QStringLiteral(
                                  "sound: player exited %1, not repeating")
                                  .arg(code));
                        m_ringUntil = QDateTime();
                        return;
                    }
                    if (QDateTime::currentDateTime() >= m_ringUntil) {
                        logLine(QStringLiteral(
                            "sound: ring cap reached, stopping "
                            "(notification still waiting)"));
                        m_ringUntil = QDateTime();
                        return;
                    }
                    playRingOnce();
                });
        proc->start(exe, m_ringCommand.args);
    }
    void stopRinging(const QString& why) {
        if (!m_ringUntil.isValid() && !m_ringProc) return;
        m_ringUntil = QDateTime();
        if (m_ringProc) {
            QProcess* proc = m_ringProc;
            m_ringProc = nullptr;
            proc->kill();
            proc->deleteLater();
        }
        logLine(QStringLiteral("sound: ringing stopped (%1)").arg(why));
    }

    // --- RTC wake-from-suspend -----------------------------------------
    // Batch496: env override is harness-temp-only
    // (alarmstore.h alarmdWakealarmPath); production is
    // always the real RTC node this truncating write hits.
    QString wakealarmPath() const { return alarmdWakealarmPath(); }
    qint64 readWakealarm() const {
        QFile f(wakealarmPath());
        if (!f.open(QIODevice::ReadOnly)) return -1;
        bool ok = false;
        const qint64 v = QString::fromUtf8(f.readAll()).trimmed()
                             .toLongLong(&ok);
        return ok ? v : -1;
    }
    bool writeWakealarm(qint64 epoch, QString* error) {
        // RTC drivers require clear-then-set.
        for (const qint64 value : {qint64(0), epoch}) {
            QFile f(wakealarmPath());
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                *error = QStringLiteral("cannot write %1: %2")
                             .arg(wakealarmPath(), f.errorString());
                return false;
            }
            f.write(QByteArray::number(value));
            f.close();
        }
        if (readWakealarm() != epoch) {
            *error = QStringLiteral("wakealarm readback mismatch on %1")
                         .arg(wakealarmPath());
            return false;
        }
        return true;
    }
    void clearOurWake(const QString& why) {
        if (m_ourWakealarm > 0
            && readWakealarm() == m_ourWakealarm) {
            QString err;
            if (writeWakealarm(0, &err))
                logLine(QStringLiteral("rtc: cleared our wakealarm (%1)").arg(why));
            else
                logLine(QStringLiteral("rtc: could not clear wakealarm: %1").arg(err));
        }
        m_ourWakealarm = 0;
        const QString systemctl = helperBinary("GLASS_ALARMD_SYSTEMCTL",
                                               QStringLiteral("systemctl"));
        if (!systemctl.isEmpty() && m_timerProgrammed) {
            runHelper(systemctl, {QStringLiteral("--user"),
                                  QStringLiteral("stop"),
                                  QStringLiteral("glass-alarm-wake.timer")});
            m_timerProgrammed = false;
        }
        if (m_rtcProgrammedFor.isValid()) {
            m_rtcProgrammedFor = QDateTime();
            m_rtcRoutes.clear();
            saveState();
        }
    }

    // Program a wake 60 s before the next alarm so the daemon is up and
    // evaluating when the alarm minute arrives. Only re-attempts when
    // the target/settings change (or every 15 min after a failure), so
    // the 30 s evaluate tick never spams helpers or the journal.
    void programRtcWake(const QDateTime& now) {
        const bool rtcOff = alarmdHarness()
            && QString::fromLocal8Bit(qgetenv("GLASS_ALARMD_RTC"))
                   == QStringLiteral("off");
        if (!m_nextAt.isValid() || !m_settings.wakeFromSuspend || rtcOff) {
            clearOurWake(!m_nextAt.isValid()
                             ? QStringLiteral("nothing upcoming")
                             : QStringLiteral("wake-from-suspend disabled"));
            m_rtcAttemptedFor = QDateTime();
            return;
        }
        if (m_nextAt <= now.addSecs(90)) return; // imminent; already awake
        if (m_rtcProgrammedFor == m_nextAt) return;
        if (m_rtcAttemptedFor == m_nextAt
            && m_rtcAttemptedAt.isValid()
            && m_rtcAttemptedAt.secsTo(now) < 900)
            return;
        m_rtcAttemptedFor = m_nextAt;
        m_rtcAttemptedAt = now;

        const QDateTime wakeAt = m_nextAt.addSecs(-60);
        const qint64 wakeEpoch = wakeAt.toSecsSinceEpoch();
        QStringList routes, errors;

        // Route 1: direct wakealarm write (deterministic, verifiable).
        const qint64 existing = readWakealarm();
        if (existing > now.toSecsSinceEpoch() && existing <= wakeEpoch) {
            routes << QStringLiteral("existing-wakealarm");
            logLine(QStringLiteral(
                "rtc: existing wakealarm %1 is at/before needed %2, "
                "leaving it untouched")
                        .arg(QDateTime::fromSecsSinceEpoch(existing)
                                 .toString(Qt::ISODate),
                             wakeAt.toString(Qt::ISODate)));
        } else if (existing > wakeEpoch && existing != m_ourWakealarm) {
            errors << QStringLiteral(
                "wakealarm already set later (%1) by something else; "
                "not stomping it")
                          .arg(QDateTime::fromSecsSinceEpoch(existing)
                                   .toString(Qt::ISODate));
        } else {
            QString err;
            if (writeWakealarm(wakeEpoch, &err)) {
                m_ourWakealarm = wakeEpoch;
                routes << QStringLiteral("wakealarm");
            } else {
                errors << err;
            }
        }

        // Route 2: rtcwake -m no (sets the alarm without suspending),
        // only if the direct write did not land.
        if (!routes.contains(QStringLiteral("wakealarm"))
            && !routes.contains(QStringLiteral("existing-wakealarm"))) {
            const QString rtcwake = helperBinary("GLASS_ALARMD_RTCWAKE",
                                                 QStringLiteral("rtcwake"));
            if (!rtcwake.isEmpty()) {
                const HelperResult r = runHelper(
                    rtcwake, {QStringLiteral("-m"), QStringLiteral("no"),
                              QStringLiteral("-t"), QString::number(wakeEpoch)});
                if (r.ok) {
                    m_ourWakealarm = wakeEpoch;
                    routes << QStringLiteral("rtcwake");
                } else {
                    errors << r.detail;
                }
            }
        }

        // Route 3: transient systemd user timer, WakeSystem=true. The
        // service runs --wake-ping, which also restarts the daemon if
        // it died before suspend. Honest limit: the user manager needs
        // wakealarm write permission for WakeSystem to actually wake.
        const QString systemdRun = helperBinary("GLASS_ALARMD_SYSTEMD_RUN",
                                                QStringLiteral("systemd-run"));
        if (!systemdRun.isEmpty()) {
            const QString systemctl = helperBinary(
                "GLASS_ALARMD_SYSTEMCTL", QStringLiteral("systemctl"));
            if (!systemctl.isEmpty() && m_timerProgrammed)
                runHelper(systemctl, {QStringLiteral("--user"),
                                      QStringLiteral("stop"),
                                      QStringLiteral("glass-alarm-wake.timer")});
            const HelperResult r = runHelper(systemdRun, {
                QStringLiteral("--user"), QStringLiteral("--collect"),
                QStringLiteral("--unit=glass-alarm-wake"),
                QStringLiteral("--description=Glass Clock wake for next alarm"),
                QStringLiteral("--on-calendar=%1")
                    .arg(wakeAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))),
                QStringLiteral("--timer-property=WakeSystem=true"),
                QStringLiteral("--timer-property=AccuracySec=1s"),
                QCoreApplication::applicationFilePath(),
                QStringLiteral("--wake-ping")});
            if (r.ok) {
                routes << QStringLiteral("systemd-timer(WakeSystem)");
                m_timerProgrammed = true;
            } else {
                errors << r.detail;
            }
        }

        if (!routes.isEmpty()) {
            m_rtcProgrammedFor = m_nextAt;
            m_rtcRoutes = routes;
            // Keep partial failures visible in state: e.g. timer-only
            // success still needs wakealarm permission at suspend time.
            m_rtcError = errors.join(QStringLiteral("; "));
            logLine(QStringLiteral("rtc: wake programmed for %1 (alarm %2) via %3%4")
                        .arg(wakeAt.toString(Qt::ISODate),
                             m_nextAt.toString(Qt::ISODate),
                             routes.join(QStringLiteral("+")),
                             errors.isEmpty()
                                 ? QString()
                                 : QStringLiteral("; other routes failed: ")
                                       + errors.join(QStringLiteral("; "))));
        } else {
            m_rtcProgrammedFor = QDateTime();
            m_rtcRoutes.clear();
            m_rtcError = errors.isEmpty()
                ? QStringLiteral("no RTC route available")
                : errors.join(QStringLiteral("; "));
            logLine(QStringLiteral(
                "rtc: wake NOT programmed for alarm %1 -- %2. "
                "Alarm will fire on resume within the missed window.")
                        .arg(m_nextAt.toString(Qt::ISODate), m_rtcError));
        }
        saveState();
    }

private slots:
    void onActionInvoked(uint notificationId, const QString& action) {
        const auto it = m_notifications.constFind(notificationId);
        if (it == m_notifications.constEnd()) return;
        const QString alarmId = it->first, label = it->second;
        m_notifications.erase(it);
        if (action == QStringLiteral("snooze")) {
            stopRinging(QStringLiteral("snoozed"));
            writeSnooze(alarmId, label);
        } else {
            // Missed-alarm notifications carry no alarmId; dismissing
            // one must not silence a different, currently ringing alarm.
            if (!alarmId.isEmpty())
                stopRinging(QStringLiteral("dismissed"));
            logLine(QStringLiteral("notification %1 dismissed").arg(notificationId));
        }
    }

private:
    QList<Alarm> m_alarms;
    QJsonObject m_snooze;
    QDateTime m_lastRun;
    bool m_firstRun = false;
    bool m_constructing = true;
    int m_missedWindowMin = 15;
    QStringList m_fired;
    QJsonArray m_missed;
    QStringList m_missedDismissed;
    AlarmSettings m_settings;
    SleepSchedule m_sleep;
    PersistedTimer m_persistedTimer;
    QProcess* m_ringProc = nullptr;
    QDateTime m_ringUntil;
    SoundPlayerCommand m_ringCommand;
    QDateTime m_rtcProgrammedFor;
    QDateTime m_rtcAttemptedFor;
    QDateTime m_rtcAttemptedAt;
    QStringList m_rtcRoutes;
    QString m_rtcError;
    qint64 m_ourWakealarm = 0;
    bool m_timerProgrammed = false;
    QDateTime m_nextAt;
    QString m_nextWhat;
    QMap<uint, QPair<QString, QString>> m_notifications;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QTimer m_timer;
};

namespace {
int g_signalPipe[2] = {-1, -1};
void signalHandler(int) {
    const char byte = 1;
    (void)!::write(g_signalPipe[1], &byte, 1);
}
} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-alarmd"));
    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--help")) || args.contains(QStringLiteral("-h"))) {
        std::printf("glass-alarmd -- Glass Clock background alarm daemon\n"
                    "Reads %s (shared with the Clock app), fires desktop\n"
                    "notifications + repeating sound, programs RTC wake.\n"
                    "Env: GLASS_CLOCK_DATA_DIR, GLASS_ALARMS_FILE,\n"
                    "GLASS_ALARM_SOUND, GLASS_ALARM_SOUND_DIR,\n"
                    "GLASS_ALARMD_MISSED_WINDOW_MIN (default 15),\n"
                    "GLASS_ALARMD_RING_SECONDS (default 300),\n"
                    "GLASS_ALARMD_RTC=off, GLASS_ALARMD_WAKEALARM (temp fake\n"
                    "under GLASS_CLOCK_TEST_HARNESS=1 only),\n"
                    "GLASS_ALARMD_SYSTEMD_RUN / _SYSTEMCTL / _RTCWAKE\n"
                    "(data/sound overrides: harness+temp only, batch521;\n"
                    "timing + \"off\" hooks: GLASS_CLOCK_TEST_HARNESS=1 only;\n"
                    "helper path overrides: trusted-dir only, or temp fake\n"
                    "under the same opt-in).\n"
                    "  --check      print alarms/sound/RTC state and exit\n"
                    "  --wake-ping  run by the WakeSystem timer after a\n"
                    "               wake: ping the daemon, or start it\n",
                    qPrintable(alarmsPath()));
        return 0;
    }
    if (args.contains(QStringLiteral("--wake-ping"))) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            const QDBusMessage reply = bus.call(
                QDBusMessage::createMethodCall(
                    QStringLiteral("org.glassos.AlarmDaemon"),
                    QStringLiteral("/org/glassos/AlarmDaemon"),
                    QStringLiteral("org.glassos.AlarmDaemon"),
                    QStringLiteral("Ping")),
                QDBus::Block, 2000);
            if (reply.type() == QDBusMessage::ReplyMessage) {
                logLine(QStringLiteral("wake-ping: daemon already running"));
                return 0;
            }
        }
        // Daemon died before suspend (or no bus): start it detached; it
        // evaluates missed/next alarms on startup. Security
        // batch68: scrubbed env like every other clock child --
        // the static startDetached handed the long-lived daemon
        // the full inherited env (LD_PRELOAD/BASH_ENV planted in
        // the user-manager env rode in and persisted).
        QProcess respawn;
        respawn.setProgram(QCoreApplication::applicationFilePath());
        respawn.setProcessEnvironment(scrubbedClockEnvironment());
        qint64 respawnPid = 0;
        const bool started = respawn.startDetached(&respawnPid);
        logLine(QStringLiteral("wake-ping: daemon not reachable, start %1")
                    .arg(started ? QStringLiteral("requested")
                                 : QStringLiteral("FAILED")));
        return started ? 0 : 1;
    }
    if (args.contains(QStringLiteral("--check"))) {
        QList<Alarm> alarms;
        QString err;
        if (!loadAlarms(alarmsPath(), alarms, &err)) {
            std::printf("error: %s\n", qPrintable(err));
            return 1;
        }
        const QDateTime now = QDateTime::currentDateTime();
        std::printf("%lld alarm(s) in %s\n", qsizetype(alarms.size()),
                    qPrintable(alarmsPath()));
        for (const Alarm& a : alarms) {
            const QDateTime next = nextOccurrence(a, now);
            std::printf("  %s %s enabled=%d days=%s next=%s\n",
                        qPrintable(a.time.toString(QStringLiteral("HH:mm"))),
                        qPrintable(a.label), int(a.enabled), qPrintable(a.days),
                        qPrintable(next.isValid() ? next.toString(Qt::ISODate)
                                                  : QStringLiteral("-")));
        }
        const AlarmSettings settings = loadAlarmSettings();
        bool silent = false;
        const QString soundFile = resolveAlarmSoundFile(settings, &silent);
        std::printf("sound: name=%s volume=%d file=%s\n",
                    qPrintable(settings.soundName), settings.volume,
                    silent ? "(none, silent)"
                           : soundFile.isEmpty() ? "(not found)"
                                                 : qPrintable(soundFile));
        std::printf("wakeFromSuspend: %s\n",
                    settings.wakeFromSuspend ? "on" : "off");
        const PersistedTimer timer = loadPersistedTimer();
        std::printf("timer: %s total=%ds end=%s label=%s tone=%s\n",
                    timer.running ? "running" : "not running",
                    timer.totalSeconds,
                    timer.endAtMs > 0
                        ? qPrintable(QDateTime::fromMSecsSinceEpoch(
                                         timer.endAtMs).toString(Qt::ISODate))
                        : "-",
                    qPrintable(timer.label),
                    qPrintable(timer.soundName));
        const SleepSchedule sleep = loadSleepSchedule();
        const QDateTime remindAt = nextBedtimeReminder(sleep, now);
        std::printf("sleep: enabled=%d bedtime=%s wake=%s days=%s "
                    "perDay=%d reminder=%d nextReminder=%s\n",
                    int(sleep.enabled),
                    qPrintable(sleep.bedtime.toString(
                        QStringLiteral("HH:mm"))),
                    qPrintable(sleep.wakeTime.toString(
                        QStringLiteral("HH:mm"))),
                    qPrintable(sleep.days.isEmpty()
                                   ? QStringLiteral("daily")
                                   : sleep.days),
                    int(sleep.perDay.size()),
                    int(sleep.reminder),
                    qPrintable(remindAt.isValid()
                                   ? remindAt.toString(Qt::ISODate)
                                   : QStringLiteral("-")));
        const QString wakePath = alarmdWakealarmPath();
        QFile wf(wakePath);
        if (wf.open(QIODevice::ReadOnly)) {
            const qint64 epoch = QString::fromUtf8(wf.readAll())
                                     .trimmed().toLongLong();
            std::printf("wakealarm %s: %lld (%s)\n", qPrintable(wakePath),
                        epoch,
                        epoch > 0 ? qPrintable(QDateTime::fromSecsSinceEpoch(epoch)
                                                   .toString(Qt::ISODate))
                                  : "not set");
        } else {
            std::printf("wakealarm %s: unreadable (%s)\n",
                        qPrintable(wakePath), qPrintable(wf.errorString()));
        }
        return 0;
    }

    if (::pipe(g_signalPipe) == 0) {
        std::signal(SIGTERM, signalHandler);
        std::signal(SIGINT, signalHandler);
        auto* notifier = new QSocketNotifier(g_signalPipe[0],
                                             QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [] {
            logLine(QStringLiteral("signal received, shutting down"));
            QCoreApplication::quit();
        });
    }

    logLine(QStringLiteral("starting; alarms file %1; missed window %2 min")
                .arg(alarmsPath()).arg(missedWindowMinutes()));
    AlarmDaemon daemon;
    const int rc = app.exec();
    logLine(QStringLiteral("stopped"));
    return rc;
}

#include "main.moc"
