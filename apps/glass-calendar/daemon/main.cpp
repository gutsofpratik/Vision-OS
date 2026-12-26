// glass-calendard — background alert daemon for Glass Calendar.
//
// Reads the SAME events.json the Calendar app writes (same
// GlassOS/glass-calendar AppDataLocation) through the app's own
// CalendarBackend, so recurrence expansion, EXDATEs, overrides and
// multi-day spans behave identically in the app and here — there is
// no second recurrence engine to drift. The daemon never writes
// events.json; its own bookkeeping is alertd-state.json beside it.
//
// Behaviour (see daemon/README.md for the full contract):
//  - Watches events.json + its directory (atomic saves replace the
//    inode), debounced, and reschedules. Also re-checks at least
//    every 60 s so suspend/resume and clock changes are picked up.
//  - An occurrence with alertMinutes >= 0 fires at start - offset
//    (all-day events anchor at 09:00 local on the start day) as an
//    org.freedesktop.Notifications notification with Snooze
//    10 min / Dismiss actions — the same pattern as glass-alarmd.
//  - Overdue alerts whose event has not started yet still fire
//    (daemon was off / event created inside its alert window);
//    alerts for events that already started fire only within a
//    15-minute grace window, older ones are baselined silently so
//    a restart never produces a notification storm.
//  - Cancelled events, completed to-dos and invitations the user
//    declined do not alert. Delivery failure is logged and retried
//    a bounded number of times, never claimed as success.
//  - Owns org.glassos.CalendarDaemon on the session bus (single
//    instance; Status()/Ping()). The Calendar UI checks ListNames
//    — deliberately not isServiceRegistered, which would activate
//    the daemon — to label whether alerts will actually fire.
//  - --check prints the next alerts and state, then exits.
#include "backend.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <cstdio>
#include <memory>

namespace {
QString dataDir() {
    return QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
}
// Test-only timing overrides (missed-window / snooze seconds):
// honoured ONLY under explicit GLASS_CALENDAR_TEST_HARNESS=1
// (security batch546). A leaked session/user-manager env must
// not resurrect ancient alerts (huge missed window), suppress
// missed alerts (0), or turn Snooze into an immediate-refire
// loop (0s) / effective dismiss (INT_MAX) in production calendard.
int envInt(const char* name, int fallback) {
    if (qEnvironmentVariable("GLASS_CALENDAR_TEST_HARNESS") != QStringLiteral("1"))
        return fallback;
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(name, &ok);
    return ok && v >= 0 ? v : fallback;
}
struct Alert {
    QString key;        // seriesId|occurrenceDate|offset|start
    QString title;
    QString location;
    QDateTime start;
    QDateTime fireAt;   // start - alertMinutes (before snooze)
    bool allDay = false;
};
} // namespace

class CalendarDaemon : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.glassos.CalendarDaemon")
public:
    explicit CalendarDaemon(QObject* parent = nullptr) : QObject(parent) {
        m_missedMinutes = envInt("GLASS_CALENDARD_MISSED_MINUTES", 15);
        m_snoozeSeconds = envInt("GLASS_CALENDARD_SNOOZE_SECONDS", 600);
        loadState();
        reload();
        QDir().mkpath(dataDir());
        m_watcher.addPath(dataDir());
        const QString events = dataDir() + QStringLiteral("/events.json");
        if (QFile::exists(events)) m_watcher.addPath(events);
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, this,
                [this](const QString&) { queueReload(); });
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
                [this](const QString&) { queueReload(); });
        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, [this] { tick(); });
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected())
            bus.connect(QStringLiteral("org.freedesktop.Notifications"),
                        QStringLiteral("/org/freedesktop/Notifications"),
                        QStringLiteral("org.freedesktop.Notifications"),
                        QStringLiteral("ActionInvoked"), this,
                        SLOT(onActionInvoked(uint, QString)));
    }

    Q_SCRIPTABLE QString Ping() { return QStringLiteral("pong"); }
    Q_SCRIPTABLE QString Status() {
        const QDateTime now = QDateTime::currentDateTime();
        const QList<Alert> alerts = collect();
        int due = 0;
        QDateTime next;
        for (const Alert& a : alerts) {
            const QDateTime eff = effectiveFire(a);
            if (isDue(a, now)) ++due;
            else if (eff > now && (!next.isValid() || eff < next)) next = eff;
        }
        return QStringLiteral("alerts=%1 due=%2 next=%3 fired=%4 "
                              "snoozed=%5 lastError=%6")
            .arg(alerts.size()).arg(due)
            .arg(next.isValid() ? next.toString(Qt::ISODate)
                                : QStringLiteral("none"))
            .arg(m_fired.size()).arg(m_snoozes.size())
            .arg(m_lastError.isEmpty() ? QStringLiteral("none")
                                       : m_lastError);
    }

    void start() { tick(); }

    // --check: human-readable schedule + state, no firing.
    int check() {
        const QDateTime now = QDateTime::currentDateTime();
        std::printf("data dir: %s\n", qPrintable(dataDir()));
        std::printf("events stored: %lld\n",
                    (long long)m_backend->events().size());
        QDBusConnection bus = QDBusConnection::sessionBus();
        bool running = false;
        if (bus.isConnected()) {
            const QDBusMessage reply = bus.call(
                QDBusMessage::createMethodCall(
                    QStringLiteral("org.freedesktop.DBus"),
                    QStringLiteral("/org/freedesktop/DBus"),
                    QStringLiteral("org.freedesktop.DBus"),
                    QStringLiteral("ListNames")),
                QDBus::Block, 1000);
            if (reply.type() == QDBusMessage::ReplyMessage
                && !reply.arguments().isEmpty())
                running = reply.arguments().first().toStringList()
                    .contains(QStringLiteral("org.glassos.CalendarDaemon"));
        }
        std::printf("session bus: %s; daemon running: %s\n",
                    bus.isConnected() ? "connected" : "unavailable",
                    running ? "yes" : "no");
        const QList<Alert> alerts = collect();
        int shown = 0;
        for (const Alert& a : alerts) {
            const QDateTime eff = effectiveFire(a);
            if (eff <= now && !isDue(a, now)) continue; // baselined past
            std::printf("alert %s  \"%s\" starts %s%s%s\n",
                        qPrintable(eff.toString(Qt::ISODate)),
                        qPrintable(a.title),
                        qPrintable(a.start.toString(Qt::ISODate)),
                        a.allDay ? " (all day)" : "",
                        isDue(a, now) ? "  [due now]" : "");
            if (++shown >= 10) break;
        }
        if (shown == 0)
            std::printf("no alerts scheduled in the next 400 days\n");
        std::printf("state: fired=%lld snoozed=%lld lastError=%s\n",
                    (long long)m_fired.size(), (long long)m_snoozes.size(),
                    m_lastError.isEmpty() ? "none" : qPrintable(m_lastError));
        return 0;
    }

private slots:
    void onActionInvoked(uint id, const QString& action) {
        const QString key = m_notifKeys.take(id);
        if (key.isEmpty()) return;
        if (action == QStringLiteral("snooze")) {
            const QDateTime until = QDateTime::currentDateTime()
                .addSecs(m_snoozeSeconds);
            QVariantMap s = m_snoozes.value(key).toMap();
            s[QStringLiteral("until")] = until.toString(Qt::ISODate);
            s[QStringLiteral("count")] =
                s.value(QStringLiteral("count")).toInt() + 1;
            m_snoozes[key] = s;
            saveState();
            std::fprintf(stderr, "[glass-calendard] snoozed %s until %s\n",
                         qPrintable(key), qPrintable(until.toString(Qt::ISODate)));
            schedule();
        }
        // "dismiss" needs nothing: the alert is already marked fired.
    }

private:
    void queueReload() {
        if (m_reloadQueued) return;
        m_reloadQueued = true;
        QTimer::singleShot(300, this, [this] {
            m_reloadQueued = false;
            reload();
            const QString events =
                dataDir() + QStringLiteral("/events.json");
            if (QFile::exists(events)
                && !m_watcher.files().contains(events))
                m_watcher.addPath(events);
            tick();
        });
    }
    void reload() {
        // Fresh backend = fresh read of events.json through the
        // app's own loader/normalizer. The daemon never persists
        // events, so it cannot fight the app over the file.
        m_backend = std::make_unique<CalendarBackend>();
    }

    QList<Alert> collect() const {
        QList<Alert> out;
        const QDate today = QDate::currentDate();
        // Yesterday (grace window) .. +400 days (a yearly series
        // always has its next occurrence inside; the 60 s re-check
        // brings farther events into the window as time passes).
        const QVariantList occ = m_backend->eventsInRange(
            today.addDays(-1).toString(Qt::ISODate),
            today.addDays(400).toString(Qt::ISODate));
        for (const QVariant& v : occ) {
            const QVariantMap m = v.toMap();
            const int offset =
                m.value(QStringLiteral("alertMinutes"), -1).toInt();
            if (offset < 0) continue;
            if (m.value(QStringLiteral("status")).toString()
                    == QStringLiteral("CANCELLED"))
                continue;
            if (m.value(QStringLiteral("kind")).toString()
                    == QStringLiteral("todo")
                && (m.value(QStringLiteral("status")).toString()
                        == QStringLiteral("COMPLETED")
                    || m.value(QStringLiteral("percentComplete")).toInt()
                           >= 100))
                continue;
            if (m.value(QStringLiteral("selfPartstat")).toString()
                    == QStringLiteral("DECLINED"))
                continue;
            const QDate date = QDate::fromString(
                m.value(QStringLiteral("date")).toString(), Qt::ISODate);
            if (!date.isValid()) continue;
            const QTime time = QTime::fromString(
                m.value(QStringLiteral("time")).toString(),
                QStringLiteral("HH:mm"));
            Alert a;
            a.allDay = !time.isValid();
            // All-day anchor: 09:00 local on the start day, so
            // "1 day before" means 09:00 the day before (macOS
            // grammar), never midnight.
            a.start = QDateTime(date, a.allDay ? QTime(9, 0) : time);
            a.fireAt = a.start.addSecs(-qint64(offset) * 60);
            a.title = m.value(QStringLiteral("title")).toString();
            a.location = m.value(QStringLiteral("location")).toString();
            a.key = m.value(QStringLiteral("seriesId")).toString()
                + QLatin1Char('|')
                + m.value(QStringLiteral("occurrenceDate")).toString()
                + QLatin1Char('|') + QString::number(offset)
                + QLatin1Char('|') + a.start.toString(Qt::ISODate);
            out << a;
        }
        std::sort(out.begin(), out.end(), [](const Alert& x, const Alert& y) {
            return x.fireAt < y.fireAt;
        });
        return out;
    }

    QDateTime effectiveFire(const Alert& a) const {
        const QDateTime snoozeUntil = QDateTime::fromString(
            m_snoozes.value(a.key).toMap()
                .value(QStringLiteral("until")).toString(),
            Qt::ISODate);
        return snoozeUntil.isValid() && snoozeUntil > a.fireAt
            ? snoozeUntil : a.fireAt;
    }
    bool alreadyFired(const Alert& a) const {
        const QDateTime firedAt = QDateTime::fromString(
            m_fired.value(a.key).toString(), Qt::ISODate);
        return firedAt.isValid() && firedAt >= effectiveFire(a);
    }
    bool isDue(const Alert& a, const QDateTime& now) const {
        const QDateTime eff = effectiveFire(a);
        if (eff > now || alreadyFired(a)) return false;
        // Event still ahead: fire however overdue the alert is
        // (created inside its window, daemon was off). Event
        // already started: only inside the grace window.
        return a.start > now
            || eff.secsTo(now) <= qint64(m_missedMinutes) * 60;
    }

    QString bodyFor(const Alert& a, const QDateTime& now) const {
        const qint64 mins = now.secsTo(a.start) / 60;
        QString when;
        if (a.allDay) {
            const QDate d = a.start.date();
            when = d == now.date() ? QStringLiteral("All day today")
                : d == now.date().addDays(1)
                    ? QStringLiteral("All day tomorrow")
                    : QStringLiteral("All day %1")
                          .arg(d.toString(QStringLiteral("ddd d MMM")));
        } else if (mins > 0 && mins < 60) {
            when = QStringLiteral("Starts in %1 minute%2 · %3")
                .arg(mins).arg(mins == 1 ? QString() : QStringLiteral("s"))
                .arg(a.start.toString(QStringLiteral("HH:mm")));
        } else if (mins >= 60 && mins < 60 * 24) {
            const qint64 h = mins / 60;
            when = QStringLiteral("Starts in %1 hour%2 · %3")
                .arg(h).arg(h == 1 ? QString() : QStringLiteral("s"))
                .arg(a.start.toString(QStringLiteral("ddd HH:mm")));
        } else if (mins >= 60 * 24) {
            when = QStringLiteral("Starts %1")
                .arg(a.start.toString(QStringLiteral("ddd d MMM, HH:mm")));
        } else if (mins > -60) {
            when = QStringLiteral("Starting now · %1")
                .arg(a.start.toString(QStringLiteral("HH:mm")));
        } else {
            when = QStringLiteral("Started %1")
                .arg(a.start.toString(QStringLiteral("ddd d MMM, HH:mm")));
        }
        if (!a.location.isEmpty()) when += QStringLiteral(" · ") + a.location;
        return when;
    }

    bool notify(const Alert& a, const QDateTime& now) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            m_lastError = QStringLiteral(
                "no session bus; notification not delivered");
            return false;
        }
        QVariantMap hints;
        hints[QStringLiteral("urgency")] = uchar(1); // normal
        hints[QStringLiteral("category")] =
            QStringLiteral("x-glass-calendar.alert");
        hints[QStringLiteral("desktop-entry")] =
            QStringLiteral("org.glassos.Calendar");
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("/org/freedesktop/Notifications"),
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("Notify"));
        msg << QStringLiteral("Calendar") << uint(0)
            << QStringLiteral("org.glassos.Calendar") << a.title
            << bodyFor(a, now)
            << QStringList{QStringLiteral("snooze"),
                           QStringLiteral("Snooze 10 min"),
                           QStringLiteral("dismiss"),
                           QStringLiteral("Dismiss")}
            << hints << int(0); // never expire until acted on
        const QDBusMessage reply = bus.call(msg, QDBus::Block, 3000);
        if (reply.type() != QDBusMessage::ReplyMessage) {
            m_lastError = QStringLiteral(
                "org.freedesktop.Notifications unreachable: %1")
                .arg(reply.errorMessage());
            return false;
        }
        m_lastError.clear();
        if (!reply.arguments().isEmpty())
            m_notifKeys[reply.arguments().first().toUInt()] = a.key;
        return true;
    }

    void tick() {
        const QDateTime now = QDateTime::currentDateTime();
        bool stateChanged = false;
        for (const Alert& a : collect()) {
            const QDateTime eff = effectiveFire(a);
            if (eff > now || alreadyFired(a)) continue;
            if (!isDue(a, now)) {
                // Stale (event long started): baseline silently so
                // restarts and long daemon-off periods never storm.
                m_fired[a.key] = eff.toString(Qt::ISODate);
                stateChanged = true;
                continue;
            }
            if (notify(a, now)) {
                m_fired[a.key] = eff.toString(Qt::ISODate);
                m_attempts.remove(a.key);
                stateChanged = true;
                std::fprintf(stderr,
                             "[glass-calendard] alert fired: \"%s\" "
                             "(starts %s)\n",
                             qPrintable(a.title),
                             qPrintable(a.start.toString(Qt::ISODate)));
            } else {
                // Bounded retry on the 60 s re-check; after that
                // the failure stands in state/log, honestly.
                const int tries = m_attempts.value(a.key) + 1;
                m_attempts[a.key] = tries;
                std::fprintf(stderr,
                             "[glass-calendard] alert NOT delivered "
                             "(attempt %d): \"%s\" — %s\n",
                             tries, qPrintable(a.title),
                             qPrintable(m_lastError));
                if (tries >= 3) {
                    m_fired[a.key] = eff.toString(Qt::ISODate);
                    stateChanged = true;
                }
            }
        }
        if (stateChanged) saveState();
        schedule();
    }

    void schedule() {
        const QDateTime now = QDateTime::currentDateTime();
        qint64 ms = 60000; // re-check cap: suspend/clock/file races
        for (const Alert& a : collect()) {
            const QDateTime eff = effectiveFire(a);
            if (eff > now && !alreadyFired(a))
                ms = qMin(ms, qMax<qint64>(250, now.msecsTo(eff)));
        }
        m_timer.start(int(ms));
    }

    QString statePath() const {
        return dataDir() + QStringLiteral("/alertd-state.json");
    }
    void loadState() {
        QFile f(statePath());
        if (!f.open(QIODevice::ReadOnly)) return;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject()) {
            // Corrupt state: start clean and log — worst case an
            // alert inside its grace window fires once more.
            std::fprintf(stderr,
                         "[glass-calendard] alertd-state.json unreadable; "
                         "starting with empty alert state\n");
            return;
        }
        const QVariantMap root = doc.object().toVariantMap();
        m_fired = root.value(QStringLiteral("fired")).toMap();
        m_snoozes = root.value(QStringLiteral("snoozes")).toMap();
        m_lastError = root.value(QStringLiteral("lastError")).toString();
        // Prune bookkeeping older than 90 days so state stays small.
        const QDateTime cutoff =
            QDateTime::currentDateTime().addDays(-90);
        for (auto it = m_fired.begin(); it != m_fired.end();) {
            const QDateTime at =
                QDateTime::fromString(it.value().toString(), Qt::ISODate);
            if (at.isValid() && at < cutoff) it = m_fired.erase(it);
            else ++it;
        }
    }
    void saveState() {
        QDir().mkpath(dataDir());
        QVariantMap root;
        root[QStringLiteral("fired")] = m_fired;
        root[QStringLiteral("snoozes")] = m_snoozes;
        root[QStringLiteral("lastError")] = m_lastError;
        root[QStringLiteral("lastRun")] =
            QDateTime::currentDateTime().toString(Qt::ISODate);
        QSaveFile f(statePath());
        if (f.open(QIODevice::WriteOnly)) {
            // Short write (full disk / size limit) must not commit a
            // truncated state over the previous one (batch120).
            const QByteArray bytes =
                QJsonDocument(QJsonObject::fromVariantMap(root)).toJson();
            if (f.write(bytes) != bytes.size() || !f.flush())
                f.cancelWriting();
            else
                f.commit();
        }
    }

    std::unique_ptr<CalendarBackend> m_backend;
    QFileSystemWatcher m_watcher;
    QTimer m_timer;
    bool m_reloadQueued = false;
    QVariantMap m_fired;    // key -> effective fire time last fired
    QVariantMap m_snoozes;  // key -> {until, count}
    QMap<QString, int> m_attempts;
    QMap<uint, QString> m_notifKeys;
    QString m_lastError;
    int m_missedMinutes = 15;
    int m_snoozeSeconds = 600;
};

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    // Same org/app names as glass-calendar: AppDataLocation must
    // resolve to the app's data folder, where events.json lives.
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--help"))
        || args.contains(QStringLiteral("-h"))) {
        std::printf("glass-calendard — Glass Calendar alert daemon\n"
                    "  (no args)  run in the foreground (systemd user "
                    "unit does this)\n"
                    "  --check    print next alerts + state, exit\n");
        return 0;
    }
    CalendarDaemon daemon;
    if (args.contains(QStringLiteral("--check"))) return daemon.check();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.registerObject(QStringLiteral("/org/glassos/CalendarDaemon"),
                           &daemon,
                           QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(
                QStringLiteral("org.glassos.CalendarDaemon"))) {
            std::fprintf(stderr,
                         "[glass-calendard] org.glassos.CalendarDaemon "
                         "already owned; another instance is running\n");
            return 75; // EX_TEMPFAIL: unit RestartPreventExitStatus
        }
    } else {
        // No session bus: keep scheduling; delivery failures are
        // logged per alert (never faked). Single-instance cannot
        // be enforced without the bus — state dedupe still applies.
        std::fprintf(stderr,
                     "[glass-calendard] no session bus; alerts will "
                     "be attempted and failures logged\n");
    }
    daemon.start();
    return app.exec();
}

#include "main.moc"
