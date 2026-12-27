// glass-remindd — background notification daemon for Glass Reminders.
//
// Reads the SAME reminders.json the Reminders app writes (same
// GlassOS/glass-reminders AppDataLocation) so due reminders notify
// while the app is closed — the same pattern as glass-calendard /
// glass-alarmd. Unlike Calendar, the daemon does NOT link the app
// backend: RemindersBackend's constructor normalises and may
// persist() on load, and a daemon must never write reminders.json
// or fight the running app over it. The format is a flat JSON list
// with no recurrence expansion to share (a repeating reminder's
// next occurrence is spawned by the app on completion, as a new
// item with a new id), so the daemon parses it directly with the
// same strict validation the backend applies (due is
// "yyyy-MM-dd[ HH:mm]", anything else is skipped, never guessed).
// Its own bookkeeping is remindd-state.json beside reminders.json.
//
// Behaviour (see daemon/README.md for the full contract):
//  - Watches reminders.json + reminder-lists.json + their directory
//    (atomic saves replace the inode), debounced, and reschedules.
//    Also re-checks at least every 60 s so suspend/resume and clock
//    changes are picked up.
//  - An open reminder with a due date fires at the due moment;
//    date-only dues anchor at 09:00 local that day (the app's own
//    dueToday / repeat-spawn anchor), never midnight. An "early"
//    preference ("5 minutes before" … "1 day before") fires an
//    additional earlier notification; the at-due one still fires.
//  - Open subtasks with their own due date fire at that moment,
//    naming their parent. Completed reminders/subtasks and
//    reminders with no due date never fire. Location reminders do
//    not exist yet (no geofence backend) and are not faked here.
//  - Overdue: an early alert whose reminder is not due yet fires
//    however overdue it is (daemon was off / created inside its
//    early window); an at-due alert fires within a grace window
//    (default 24 h — a reminder missed while the machine was off
//    is still worth surfacing once), older ones are baselined
//    silently so a first run over years of overdue items never
//    produces a notification storm.
//  - Notifications carry Snooze 10 min / Dismiss actions (the
//    calendard/alarmd pattern). There is deliberately no Complete
//    action: the app holds reminders in memory and persist()
//    would clobber a daemon-side completion, so offering it would
//    be a lie. Delivery failure is logged and retried a bounded
//    number of times, never claimed as success.
//  - Owns org.glassos.RemindersDaemon on the session bus (single
//    instance; Status()/Ping()). The Reminders UI checks ListNames
//    — deliberately not isServiceRegistered, which would activate
//    the daemon — to label whether notifications will actually fire.
//  - --check prints the next notifications and state, then exits.
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include "glasswallpaper.h"
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// Settings > Privacy > Reminders master switch (batch945): no
// portal table enforces it, so the daemon reads it itself --
// shared store first, legacy Settings-local copy second, on.
bool remindersMasterOn() {
    const QString key = QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-reminders");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings st(QStringLiteral("GlassOS"),
                 QStringLiteral("glass-settings"));
    return st.value(QStringLiteral("glass-settings-team1/")
                        + key.mid(10),
                    true)
        .toBool();
}
QString dataDir() {
    return QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
}

// Bounded regular-file-only store read (batch401, mirrors the
// app): a planted FIFO must not hang reload(), a /dev/zero
// symlink must not stream forever, a huge store is refused.
// Returns false for missing/non-regular/oversize alike; the
// daemon is read-only and never moves anything aside.
constexpr qint64 kMaxRemindersStoreBytes = 8 * 1024 * 1024;
bool readBoundedStore(const QString& path, QByteArray* out) {
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)
            || st.st_size > kMaxRemindersStoreBytes) {
        ::close(fd);
        return false;
    }
    QByteArray data;
    bool ok = true;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxRemindersStoreBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (!ok) return false;
    *out = data;
    return true;
}
// Test-only timing overrides (missed-window / snooze seconds):
// honoured ONLY under explicit GLASS_REMINDERS_TEST_HARNESS=1
// (security batch546). A leaked session/user-manager env must
// not resurrect ancient alerts (huge missed window), suppress
// missed alerts (0), or turn Snooze into an immediate-refire
// loop (0s) / effective dismiss (INT_MAX) in production remindd.
int envInt(const char* name, int fallback) {
    if (qEnvironmentVariable("GLASS_REMINDERS_TEST_HARNESS") != QStringLiteral("1"))
        return fallback;
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(name, &ok);
    return ok && v >= 0 ? v : fallback;
}
struct Alert {
    QString key;        // id|due|offsetMinutes (subtask: parent/sub|due|0)
    QString title;
    QString parentTitle; // subtasks only
    QString listName;
    QDateTime due;
    QDateTime fireAt;   // due - offset (before snooze)
    int offsetMinutes = 0;
    bool dateOnly = false;
};
// "yyyy-MM-dd" anchors 09:00 local; "yyyy-MM-dd HH:mm" is itself.
// Anything else is invalid (mirrors the backend's validDue).
QDateTime dueMoment(const QString& due, bool* dateOnly) {
    *dateOnly = due.size() == 10;
    if (*dateOnly) {
        const QDate d = QDate::fromString(due, Qt::ISODate);
        return d.isValid() ? QDateTime(d, QTime(9, 0)) : QDateTime();
    }
    return QDateTime::fromString(due, QStringLiteral("yyyy-MM-dd HH:mm"));
}
// "None"/"" -> 0; "5 minutes before", "1 hour before", "1 day
// before" -> minutes. Unknown text -> 0 (no early alert invented).
int earlyMinutes(const QString& early) {
    static const QRegularExpression re(
        QStringLiteral("^(\\d+)\\s+(minute|hour|day)s?\\s+before$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(early.trimmed());
    if (!m.hasMatch()) return 0;
    const qint64 n = m.captured(1).toLongLong();
    if (n <= 0 || n > 40320) return 0; // cap: 4 weeks, like Calendar
    const QString unit = m.captured(2).toLower();
    const qint64 mins = unit == QStringLiteral("day") ? n * 1440
                      : unit == QStringLiteral("hour") ? n * 60 : n;
    return mins <= 40320 ? int(mins) : 0;
}
} // namespace

class RemindersDaemon : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.glassos.RemindersDaemon")
public:
    explicit RemindersDaemon(QObject* parent = nullptr) : QObject(parent) {
        m_missedMinutes = envInt("GLASS_REMINDD_MISSED_MINUTES", 1440);
        m_snoozeSeconds = envInt("GLASS_REMINDD_SNOOZE_SECONDS", 600);
        loadState();
        reload();
        QDir().mkpath(dataDir());
        m_watcher.addPath(dataDir());
        for (const QString& name : {QStringLiteral("/reminders.json"),
                                    QStringLiteral("/reminder-lists.json")}) {
            const QString path = dataDir() + name;
            if (QFile::exists(path)) m_watcher.addPath(path);
        }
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
        if (!remindersMasterOn()) { m_alerts.clear(); return QStringLiteral("reminders=off"); }
        const QDateTime now = QDateTime::currentDateTime();
        int due = 0;
        QDateTime next;
        for (const Alert& a : m_alerts) {
            const QDateTime eff = effectiveFire(a);
            if (isDue(a, now)) ++due;
            else if (eff > now && !alreadyFired(a)
                     && (!next.isValid() || eff < next)) next = eff;
        }
        return QStringLiteral("alerts=%1 due=%2 next=%3 fired=%4 "
                              "snoozed=%5 lastError=%6")
            .arg(m_alerts.size()).arg(due)
            .arg(next.isValid() ? next.toString(Qt::ISODate)
                                : QStringLiteral("none"))
            .arg(m_fired.size()).arg(m_snoozes.size())
            .arg(m_lastError.isEmpty() ? QStringLiteral("none")
                                       : m_lastError);
    }

    void start() { tick(); }

    // --check: human-readable schedule + state, no firing.
    int check() {
        if (!remindersMasterOn()) {
            std::printf("Reminders is off in Settings; no reminders read\n");
            return 0;
        }
        const QDateTime now = QDateTime::currentDateTime();
        std::printf("data dir: %s\n", qPrintable(dataDir()));
        std::printf("reminders stored: %d (open with a due date: %d)\n",
                    m_stored, m_openDated);
        if (!m_parseError.isEmpty())
            std::printf("reminders.json: %s\n", qPrintable(m_parseError));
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
                    .contains(QStringLiteral("org.glassos.RemindersDaemon"));
        }
        std::printf("session bus: %s; daemon running: %s\n",
                    bus.isConnected() ? "connected" : "unavailable",
                    running ? "yes" : "no");
        int shown = 0;
        for (const Alert& a : m_alerts) {
            const QDateTime eff = effectiveFire(a);
            if (eff <= now && !isDue(a, now)) continue; // baselined past
            std::printf("notify %s  \"%s\"%s due %s%s%s%s\n",
                        qPrintable(eff.toString(Qt::ISODate)),
                        qPrintable(a.title),
                        a.parentTitle.isEmpty()
                            ? ""
                            : qPrintable(QStringLiteral(" (subtask of \"%1\")")
                                             .arg(a.parentTitle)),
                        qPrintable(a.due.toString(Qt::ISODate)),
                        a.dateOnly ? " (date only, 09:00)" : "",
                        a.offsetMinutes > 0 ? " [early]" : "",
                        isDue(a, now) ? "  [due now]" : "");
            if (++shown >= 10) break;
        }
        if (shown == 0)
            std::printf("no notifications scheduled\n");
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
            std::fprintf(stderr, "[glass-remindd] snoozed %s until %s\n",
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
            for (const QString& name :
                 {QStringLiteral("/reminders.json"),
                  QStringLiteral("/reminder-lists.json")}) {
                const QString path = dataDir() + name;
                if (QFile::exists(path)
                    && !m_watcher.files().contains(path))
                    m_watcher.addPath(path);
            }
            tick();
        });
    }

    // Re-read reminders.json (+ list names). Read-only: a corrupt
    // file is logged and treated as empty, never moved or rewritten
    // (the app owns recovery; the daemon must not fight it).
    void reload() {
        if (!remindersMasterOn()) { m_alerts.clear(); m_stored = 0; m_openDated = 0; schedule(); return; }
        m_alerts.clear();
        m_stored = 0;
        m_openDated = 0;
        m_parseError.clear();
        QMap<QString, QString> listNames;
        {
            QByteArray listsRaw;
            if (readBoundedStore(
                    dataDir() + QStringLiteral("/reminder-lists.json"),
                    &listsRaw)) {
                const QJsonDocument doc = QJsonDocument::fromJson(listsRaw);
                if (doc.isArray())
                    for (const QJsonValue& v : doc.array()) {
                        const QJsonObject o = v.toObject();
                        listNames[o.value(QStringLiteral("id")).toString()] =
                            o.value(QStringLiteral("name")).toString();
                    }
            }
        }
        QByteArray raw;
        if (!readBoundedStore(
                dataDir() + QStringLiteral("/reminders.json"), &raw))
            return; // no file yet / non-regular / oversize: no alerts
        if (raw.trimmed().isEmpty()) return;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()) {
            m_parseError = QStringLiteral(
                "unreadable (%1); no notifications until the app repairs it")
                .arg(err.errorString());
            std::fprintf(stderr, "[glass-remindd] reminders.json %s\n",
                         qPrintable(m_parseError));
            return;
        }
        for (const QJsonValue& v : doc.array()) {
            const QJsonObject o = v.toObject();
            ++m_stored;
            const QString id = o.value(QStringLiteral("id")).toString();
            const QString title =
                o.value(QStringLiteral("title")).toString().trimmed();
            if (id.isEmpty() || title.isEmpty()) continue;
            if (o.value(QStringLiteral("done")).toBool()) continue;
            const QString listName =
                listNames.value(o.value(QStringLiteral("listId")).toString());
            const QString dueStr =
                o.value(QStringLiteral("due")).toString().trimmed();
            bool dateOnly = false;
            const QDateTime due = dueMoment(dueStr, &dateOnly);
            if (due.isValid()) {
                ++m_openDated;
                const int early = earlyMinutes(
                    o.value(QStringLiteral("early")).toString());
                // Early alert first, then the at-due one (macOS
                // grammar: early is additional, not a replacement).
                const QList<int> offsets =
                    early > 0 ? QList<int>{early, 0} : QList<int>{0};
                for (const int offset : offsets) {
                    Alert a;
                    a.key = id + QLatin1Char('|') + dueStr
                        + QLatin1Char('|') + QString::number(offset);
                    a.title = title;
                    a.listName = listName;
                    a.due = due;
                    a.offsetMinutes = offset;
                    a.dateOnly = dateOnly;
                    a.fireAt = due.addSecs(-qint64(offset) * 60);
                    m_alerts << a;
                }
            }
            // Open subtasks fire at their own due moment (no early
            // preference exists per subtask), naming the parent.
            for (const QJsonValue& sv :
                 o.value(QStringLiteral("subtasks")).toArray()) {
                const QJsonObject s = sv.toObject();
                const QString sid = s.value(QStringLiteral("id")).toString();
                const QString stitle =
                    s.value(QStringLiteral("title")).toString().trimmed();
                if (sid.isEmpty() || stitle.isEmpty()) continue;
                if (s.value(QStringLiteral("done")).toBool()) continue;
                const QString sdueStr =
                    s.value(QStringLiteral("due")).toString().trimmed();
                bool sDateOnly = false;
                const QDateTime sdue = dueMoment(sdueStr, &sDateOnly);
                if (!sdue.isValid()) continue;
                Alert a;
                a.key = id + QLatin1Char('/') + sid + QLatin1Char('|')
                    + sdueStr + QStringLiteral("|0");
                a.title = stitle;
                a.parentTitle = title;
                a.listName = listName;
                a.due = sdue;
                a.dateOnly = sDateOnly;
                a.fireAt = sdue;
                m_alerts << a;
            }
        }
        std::sort(m_alerts.begin(), m_alerts.end(),
                  [](const Alert& x, const Alert& y) {
                      return x.fireAt < y.fireAt;
                  });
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
        // Reminder not due yet (early alert, or snoozed early):
        // fire however overdue the alert itself is. Already due:
        // only inside the grace window.
        return a.due > now
            || eff.secsTo(now) <= qint64(m_missedMinutes) * 60;
    }

    QString bodyFor(const Alert& a, const QDateTime& now) const {
        QString when;
        const qint64 mins = now.secsTo(a.due) / 60;
        if (a.due > now && a.offsetMinutes > 0) {
            when = mins < 60
                ? QStringLiteral("Due in %1 minute%2 · %3")
                      .arg(qMax<qint64>(mins, 1))
                      .arg(mins == 1 ? QString() : QStringLiteral("s"))
                      .arg(a.due.toString(QStringLiteral("HH:mm")))
                : mins < 60 * 24
                ? QStringLiteral("Due in %1 hour%2 · %3")
                      .arg(mins / 60)
                      .arg(mins / 60 == 1 ? QString() : QStringLiteral("s"))
                      .arg(a.due.toString(QStringLiteral("ddd HH:mm")))
                : QStringLiteral("Due %1")
                      .arg(a.due.toString(QStringLiteral("ddd d MMM, HH:mm")));
        } else if (a.dateOnly && a.due.date() == now.date()) {
            when = QStringLiteral("Due today");
        } else if (a.due <= now && now.secsTo(a.due) > -3600) {
            when = a.dateOnly
                ? QStringLiteral("Due today")
                : QStringLiteral("Due now · %1")
                      .arg(a.due.toString(QStringLiteral("HH:mm")));
        } else if (a.due < now) {
            when = QStringLiteral("Overdue · was due %1")
                       .arg(a.dateOnly
                                ? a.due.toString(QStringLiteral("ddd d MMM"))
                                : a.due.toString(
                                      QStringLiteral("ddd d MMM, HH:mm")));
        } else {
            when = QStringLiteral("Due %1")
                       .arg(a.due.toString(QStringLiteral("ddd d MMM, HH:mm")));
        }
        QString body = when;
        if (!a.parentTitle.isEmpty())
            body += QStringLiteral(" · subtask of \"%1\"").arg(a.parentTitle);
        if (!a.listName.isEmpty())
            body += QStringLiteral(" · ") + a.listName;
        return body;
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
            QStringLiteral("x-glass-reminders.due");
        hints[QStringLiteral("desktop-entry")] =
            QStringLiteral("org.glassos.Reminders");
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("/org/freedesktop/Notifications"),
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("Notify"));
        msg << QStringLiteral("Reminders") << uint(0)
            << QStringLiteral("org.glassos.Reminders") << a.title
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
        if (!remindersMasterOn()) { m_alerts.clear(); schedule(); return; }
        const QDateTime now = QDateTime::currentDateTime();
        bool stateChanged = false;
        for (const Alert& a : m_alerts) {
            const QDateTime eff = effectiveFire(a);
            if (eff > now || alreadyFired(a)) continue;
            if (!isDue(a, now)) {
                // Stale (due long past): baseline silently so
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
                             "[glass-remindd] notified: \"%s\" "
                             "(due %s%s)\n",
                             qPrintable(a.title),
                             qPrintable(a.due.toString(Qt::ISODate)),
                             a.offsetMinutes > 0 ? ", early" : "");
            } else {
                // Bounded retry on the 60 s re-check; after that
                // the failure stands in state/log, honestly.
                const int tries = m_attempts.value(a.key) + 1;
                m_attempts[a.key] = tries;
                std::fprintf(stderr,
                             "[glass-remindd] notification NOT delivered "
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
        for (const Alert& a : m_alerts) {
            const QDateTime eff = effectiveFire(a);
            if (eff > now && !alreadyFired(a))
                ms = qMin(ms, qMax<qint64>(250, now.msecsTo(eff)));
        }
        m_timer.start(int(ms));
    }

    QString statePath() const {
        return dataDir() + QStringLiteral("/remindd-state.json");
    }
    void loadState() {
        QByteArray raw;
        if (!readBoundedStore(statePath(), &raw)) return;
        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (!doc.isObject()) {
            // Corrupt state: start clean and log — worst case an
            // alert inside its grace window fires once more.
            std::fprintf(stderr,
                         "[glass-remindd] remindd-state.json unreadable; "
                         "starting with empty notification state\n");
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
            const QByteArray bytes =
                QJsonDocument(QJsonObject::fromVariantMap(root)).toJson();
            // Short write (full disk): never rename a truncated
            // temp over the fired/snooze state -- cancel and keep
            // the previous state byte-exact (backend118).
            if (f.write(bytes) == bytes.size()) {
                // Security batch1060: remindd-state.json (fired
                // reminder ids/times, snoozes) saves owner-only
                // (0600) like the app stores, not default-umask
                // 0644 readable by other local accounts.
                f.setPermissions(QFileDevice::ReadOwner
                                 | QFileDevice::WriteOwner);
                if (f.commit())
                    QFile::setPermissions(
                        statePath(), QFileDevice::ReadOwner
                                         | QFileDevice::WriteOwner);
            } else
                f.cancelWriting();
        }
    }

    QList<Alert> m_alerts;
    int m_stored = 0;
    int m_openDated = 0;
    QString m_parseError;
    QFileSystemWatcher m_watcher;
    QTimer m_timer;
    bool m_reloadQueued = false;
    QVariantMap m_fired;    // key -> effective fire time last fired
    QVariantMap m_snoozes;  // key -> {until, count}
    QMap<QString, int> m_attempts;
    QMap<uint, QString> m_notifKeys;
    QString m_lastError;
    int m_missedMinutes = 1440;
    int m_snoozeSeconds = 600;
};

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    // Same org/app names as glass-reminders: AppDataLocation must
    // resolve to the app's data folder, where reminders.json lives.
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-reminders"));
    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--help"))
        || args.contains(QStringLiteral("-h"))) {
        std::printf("glass-remindd — Glass Reminders notification daemon\n"
                    "  (no args)  run in the foreground (systemd user "
                    "unit does this)\n"
                    "  --check    print next notifications + state, exit\n");
        return 0;
    }
    RemindersDaemon daemon;
    if (args.contains(QStringLiteral("--check"))) return daemon.check();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.registerObject(QStringLiteral("/org/glassos/RemindersDaemon"),
                           &daemon,
                           QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(
                QStringLiteral("org.glassos.RemindersDaemon"))) {
            std::fprintf(stderr,
                         "[glass-remindd] org.glassos.RemindersDaemon "
                         "already owned; another instance is running\n");
            return 75; // EX_TEMPFAIL: unit RestartPreventExitStatus
        }
    } else {
        // No session bus: keep scheduling; delivery failures are
        // logged per alert (never faked). Single-instance cannot
        // be enforced without the bus — state dedupe still applies.
        std::fprintf(stderr,
                     "[glass-remindd] no session bus; notifications will "
                     "be attempted and failures logged\n");
    }
    daemon.start();
    return app.exec();
}

#include "main.moc"
