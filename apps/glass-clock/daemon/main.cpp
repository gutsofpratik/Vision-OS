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
        notify(alarmId, summary, body);
        playSound();
    }

    void notify(const QString& alarmId, const QString& summary, const QString& body) {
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
        hints[QStringLiteral("urgency")] = QVariant::fromValue<uchar>(2); // critical
        hints[QStringLiteral("category")] = QStringLiteral("alarm");
        hints[QStringLiteral("desktop-entry")] = QStringLiteral("org.glassos.Clock");
        msg << QStringLiteral("Clock") << uint(0)
            << QStringLiteral("org.glassos.Clock") << summary << body
            << QStringList{QStringLiteral("snooze"), QStringLiteral("Snooze 9 min"),
                           QStringLiteral("dismiss"), QStringLiteral("Dismiss")}
            << hints << int(0); // 0 = never expire; an alarm waits for the user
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

    QString resolveSoundFile() const {
        const QString env = QString::fromLocal8Bit(qgetenv("GLASS_ALARM_SOUND"));
        if (!env.isEmpty() && QFileInfo::exists(env)) return env;
        QFile f(settingsPath());
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isArray() && !doc.array().isEmpty()) {
                const QString configured = doc.array().first().toObject()
                    .value(QStringLiteral("alarmSoundFile")).toString();
                if (!configured.isEmpty() && QFileInfo::exists(configured))
                    return configured;
            }
        }
        for (const QString& candidate : {
                 QStringLiteral("/usr/share/sounds/freedesktop/stereo/alarm-clock-elapsed.oga"),
                 QStringLiteral("/usr/share/sounds/freedesktop/stereo/bell.oga")})
            if (QFileInfo::exists(candidate)) return candidate;
        return {};
    }

    void playSound() {
        const QString file = resolveSoundFile();
        if (file.isEmpty()) {
            logLine(QStringLiteral(
                "sound: no-op (no alarm sound file/setting found -- set "
                "alarmSoundFile in settings.json or GLASS_ALARM_SOUND)"));
            return;
        }
        struct Player { QString name; QStringList args; };
        const QList<Player> players{
            {QStringLiteral("paplay"), {file}},
            {QStringLiteral("pw-play"), {file}},
            {QStringLiteral("ffplay"),
             {QStringLiteral("-nodisp"), QStringLiteral("-autoexit"),
              QStringLiteral("-loglevel"), QStringLiteral("quiet"), file}},
            {QStringLiteral("aplay"), {QStringLiteral("-q"), file}}};
        for (const Player& p : players) {
            const QString exe = QStandardPaths::findExecutable(p.name);
            if (exe.isEmpty()) continue;
            auto* proc = new QProcess(this);
            connect(proc, &QProcess::finished, this,
                    [proc, name = p.name](int code, QProcess::ExitStatus) {
                        logLine(QStringLiteral("sound: %1 exited %2").arg(name).arg(code));
                        proc->deleteLater();
                    });
            proc->start(exe, p.args);
            logLine(QStringLiteral("sound: playing %1 via %2").arg(file, p.name));
            return;
        }
        logLine(QStringLiteral(
            "sound: no-op (sound file %1 exists but no player found: "
            "paplay/pw-play/ffplay/aplay)").arg(file));
    }

private slots:
    void onActionInvoked(uint notificationId, const QString& action) {
        const auto it = m_notifications.constFind(notificationId);
        if (it == m_notifications.constEnd()) return;
        const QString alarmId = it->first, label = it->second;
        m_notifications.erase(it);
        if (action == QStringLiteral("snooze")) {
            writeSnooze(alarmId, label);
        } else {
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
                    "notifications + sound. Env: GLASS_CLOCK_DATA_DIR,\n"
                    "GLASS_ALARMS_FILE, GLASS_ALARM_SOUND,\n"
                    "GLASS_ALARMD_MISSED_WINDOW_MIN (default 15).\n"
                    "  --check   print alarms/next occurrence and exit\n",
                    qPrintable(alarmsPath()));
        return 0;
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
