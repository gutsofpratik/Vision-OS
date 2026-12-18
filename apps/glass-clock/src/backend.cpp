#include "backend.h"
#include "alarmstore.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QTimeZone>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
namespace {
QString dataFile(const QString& name) {
    // Shared with glass-alarmd (alarmstore.h): same directory the daemon
    // watches. Identical to AppDataLocation for GlassOS/glass-clock.
    const QString dir = GlassAlarm::dataDir();
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QString nowIso() { return QDateTime::currentDateTime().toString(Qt::ISODate); }
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.readAll();
    QJsonParseError e;
    auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) {
        // Never let a later save silently destroy a corrupt-but-recoverable
        // file: move it aside first (empty file = fresh start, no backup).
        if (!raw.trimmed().isEmpty())
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    // Atomic replace: a crash/power loss mid-write keeps the old file.
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return f.commit();
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

// "America/Argentina/Buenos_Aires" -> city "Buenos Aires", region "Argentina"
void splitZone(const QString& id, QString& city, QString& region) {
    const QStringList parts = id.split(QLatin1Char('/'));
    city = parts.last();
    city.replace(QLatin1Char('_'), QLatin1Char(' '));
    region = parts.size() > 1 ? parts.at(parts.size() - 2) : QString();
    region.replace(QLatin1Char('_'), QLatin1Char(' '));
}
QString offsetLabel(int seconds) {
    const int sign = seconds < 0 ? -1 : 1;
    const int a = qAbs(seconds);
    return QStringLiteral("%1%2:%3")
        .arg(sign < 0 ? QStringLiteral("-") : QStringLiteral("+"))
        .arg(a / 3600, 2, 10, QLatin1Char('0'))
        .arg((a % 3600) / 60, 2, 10, QLatin1Char('0'));
}
QString diffLabel(int diffSeconds) {
    if (diffSeconds == 0) return QStringLiteral("same time as you");
    const int a = qAbs(diffSeconds);
    const int h = a / 3600, m = (a % 3600) / 60;
    QString span;
    if (h > 0 && m > 0) span = QStringLiteral("%1h %2m").arg(h).arg(m);
    else if (h > 0) span = QStringLiteral("%1h").arg(h);
    else span = QStringLiteral("%1m").arg(m);
    return span + (diffSeconds > 0 ? QStringLiteral(" ahead of you")
                                   : QStringLiteral(" behind you"));
}
QVariantMap zoneRow(const QString& id, const QDateTime& utcNow,
                    const QDateTime& localNow, bool added) {
    QTimeZone tz(id.toUtf8());
    const QDateTime there = utcNow.toTimeZone(tz);
    QString city, region;
    splitZone(id, city, region);
    const int dayDiff = int(localNow.date().daysTo(there.date()));
    const QString day = dayDiff == 0 ? QStringLiteral("Today")
                      : dayDiff == 1 ? QStringLiteral("Tomorrow")
                      : dayDiff == -1 ? QStringLiteral("Yesterday")
                      : there.toString(QStringLiteral("ddd d MMM"));
    const int offset = tz.offsetFromUtc(utcNow);
    const int localOffset = QTimeZone::systemTimeZone().offsetFromUtc(utcNow);
    return {{QStringLiteral("id"), id},
            {QStringLiteral("city"), city},
            {QStringLiteral("region"), region},
            {QStringLiteral("time"), there.toString(QStringLiteral("HH:mm"))},
            {QStringLiteral("day"), day},
            {QStringLiteral("offset"), offsetLabel(offset)},
            {QStringLiteral("diff"), diffLabel(offset - localOffset)},
            {QStringLiteral("added"), added}};
}
bool alarmOnDay(const QVariantMap& m, int weekday) { // 1=Mon..7=Sun
    const QString days = m.value(QStringLiteral("days")).toString();
    if (days.isEmpty() || days == QStringLiteral("never")) return true;
    return days.split(QLatin1Char(',')).contains(QString::number(weekday));
}
} // namespace

ClockBackend::ClockBackend(QObject* parent) : QObject(parent) {
    refreshDaemonStatus();
    m_alarms = loadList(QStringLiteral("alarms.json"));
    for (const QVariant& v : loadList(QStringLiteral("zones.json"))) {
        const QString id = v.toMap().value(QStringLiteral("id")).toString();
        if (!id.isEmpty() && !m_zones.contains(id)) m_zones << id;
    }
    const QVariantList settings = loadList(QStringLiteral("settings.json"));
    if (!settings.isEmpty()) {
        const QVariantMap s0 = settings.first().toMap();
        m_lastTimerSeconds = s0.value(QStringLiteral("lastTimerSeconds")).toInt();
        const QString snd = s0.value(QStringLiteral("timerSound")).toString();
        if (!snd.isEmpty()) m_timerSound = snd;
    }
}

void ClockBackend::persist() {
    std::stable_sort(m_alarms.begin(), m_alarms.end(),
                     [](const QVariant& a, const QVariant& b) {
                         return a.toMap().value(QStringLiteral("time")).toString()
                              < b.toMap().value(QStringLiteral("time")).toString();
                     });
    QVariantList z;
    for (const QString& id : m_zones) z << QVariantMap{{QStringLiteral("id"), id}};
    const QVariantList settings{QVariantMap{
        {QStringLiteral("lastTimerSeconds"), m_lastTimerSeconds},
        {QStringLiteral("timerSound"), m_timerSound}}};
    const bool ok = saveList(QStringLiteral("alarms.json"), m_alarms)
                 && saveList(QStringLiteral("zones.json"), z)
                 && saveList(QStringLiteral("settings.json"), settings);
    m_error = ok ? QString()
                 : QStringLiteral("Could not write clock data in the app data folder.");
    emit changed();
}

QString ClockBackend::localTime() const {
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
}
QString ClockBackend::localDate() const {
    return QDateTime::currentDateTime().toString(QStringLiteral("dddd, d MMMM yyyy"));
}
QString ClockBackend::localZoneName() const {
    return QString::fromUtf8(QTimeZone::systemTimeZoneId());
}
QString ClockBackend::timeInZone(const QString& zoneId) const {
    QTimeZone tz(zoneId.toUtf8());
    if (!tz.isValid()) return QStringLiteral("unknown zone");
    return QDateTime::currentDateTimeUtc().toTimeZone(tz)
        .toString(QStringLiteral("ddd HH:mm"));
}
QVariantList ClockBackend::zoneDetails() const {
    const QDateTime utcNow = QDateTime::currentDateTimeUtc();
    const QDateTime localNow = QDateTime::currentDateTime();
    QVariantList out;
    for (const QString& id : m_zones)
        if (QTimeZone(id.toUtf8()).isValid())
            out << zoneRow(id, utcNow, localNow, true);
    return out;
}
QVariantList ClockBackend::searchZones(const QString& query) const {
    const QString q = query.trimmed().toLower();
    if (q.size() < 2) return {};
    const QDateTime utcNow = QDateTime::currentDateTimeUtc();
    const QDateTime localNow = QDateTime::currentDateTime();
    struct Hit { int rank; QString id; };
    QList<Hit> hits;
    for (const QByteArray& raw : QTimeZone::availableTimeZoneIds()) {
        const QString id = QString::fromUtf8(raw);
        // Hide tzdata plumbing (Etc/GMT+5, posix/, Factory, bare aliases
        // like "EST5EDT"): World Clock offers real cities only. UTC stays.
        if (!id.contains(QLatin1Char('/')) && id != QStringLiteral("UTC")) continue;
        if (id.startsWith(QStringLiteral("Etc/")) || id.startsWith(QStringLiteral("posix/"))
            || id.startsWith(QStringLiteral("right/"))) continue;
        QString city, region;
        splitZone(id, city, region);
        const QString cityL = city.toLower(), idL = id.toLower();
        int rank = -1;
        if (cityL.startsWith(q)) rank = 0;
        else if (cityL.contains(q)) rank = 1;
        else if (idL.contains(q)) rank = 2;
        if (rank >= 0) hits << Hit{rank, id};
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        return a.rank != b.rank ? a.rank < b.rank : a.id < b.id;
    });
    QVariantList out;
    for (const Hit& h : hits) {
        if (out.size() >= 24) break;
        out << zoneRow(h.id, utcNow, localNow, m_zones.contains(h.id));
    }
    return out;
}
void ClockBackend::addZone(const QString& zoneId) {
    const QString id = zoneId.trimmed();
    if (!QTimeZone(id.toUtf8()).isValid()) {
        m_error = QStringLiteral("That is not a recognised city or time zone — pick one from the suggestions.");
        emit changed();
        return;
    }
    if (!m_zones.contains(id)) m_zones << id;
    persist();
}
void ClockBackend::removeZone(const QString& zoneId) {
    m_zones.removeAll(zoneId);
    persist();
}

bool ClockBackend::validAlarmTime(const QString& time) {
    if (QTime::fromString(time.trimmed(), QStringLiteral("HH:mm")).isValid())
        return true;
    m_error = QStringLiteral("Use 24-hour HH:mm for the alarm time, e.g. 07:30.");
    emit changed();
    return false;
}
void ClockBackend::addAlarm(const QString& time, const QString& label,
                            const QString& daysCsv) {
    if (!validAlarmTime(time)) return;
    m_alarms << QVariantMap{{QStringLiteral("id"), newId()},
                            {QStringLiteral("time"), time.trimmed()},
                            {QStringLiteral("label"), label.trimmed()},
                            {QStringLiteral("enabled"), true},
                            {QStringLiteral("days"), daysCsv},
                            {QStringLiteral("armedAt"), nowIso()}};
    persist();
}
void ClockBackend::editAlarm(const QString& id, const QString& time,
                             const QString& label, const QString& daysCsv) {
    if (!validAlarmTime(time)) return;
    for (QVariant& v : m_alarms) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("time")] = time.trimmed();
            m[QStringLiteral("label")] = label.trimmed();
            m[QStringLiteral("days")] = daysCsv;
            m[QStringLiteral("enabled")] = true; // editing re-arms, like macOS
            m[QStringLiteral("armedAt")] = nowIso();
            v = m;
            break;
        }
    }
    persist();
}
void ClockBackend::toggleAlarm(const QString& id) {
    for (QVariant& v : m_alarms) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("enabled")] =
                !m.value(QStringLiteral("enabled")).toBool();
            if (m.value(QStringLiteral("enabled")).toBool())
                m[QStringLiteral("armedAt")] = nowIso();
            v = m;
            break;
        }
    }
    persist();
}
void ClockBackend::removeAlarm(const QString& id) {
    for (int i = 0; i < m_alarms.size(); ++i)
        if (m_alarms[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_alarms.removeAt(i);
            break;
        }
    persist();
}
QString ClockBackend::nextAlarm() const {
    const QDateTime now = QDateTime::currentDateTime();
    QDateTime best;
    QString bestLabel;
    for (const QVariant& v : m_alarms) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("enabled")).toBool()) continue;
        const QTime t = QTime::fromString(
            m.value(QStringLiteral("time")).toString(), QStringLiteral("HH:mm"));
        if (!t.isValid()) continue;
        for (int add = 0; add < 8; ++add) {
            const QDate date = now.date().addDays(add);
            if (!alarmOnDay(m, date.dayOfWeek())) continue;
            const QDateTime when(date, t);
            if (when <= now) continue;
            if (!best.isValid() || when < best) {
                best = when;
                bestLabel = m.value(QStringLiteral("label")).toString();
            }
            break;
        }
    }
    if (!best.isValid()) return QString();
    const int dayDiff = int(now.date().daysTo(best.date()));
    const QString day = dayDiff == 0 ? QStringLiteral("today")
                      : dayDiff == 1 ? QStringLiteral("tomorrow")
                      : best.toString(QStringLiteral("ddd d MMM"));
    QString out = best.toString(QStringLiteral("HH:mm")) + QLatin1Char(' ') + day;
    if (!bestLabel.isEmpty()) out += QStringLiteral(" · ") + bestLabel;
    return out;
}
QString ClockBackend::dueAlarm() {
    if (m_daemonRunning) return QString(); // daemon notifies; no double ring
    const QDateTime now = QDateTime::currentDateTime();
    const QString stamp = now.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    if (!m_snoozeAt.isEmpty() && m_snoozeAt == stamp) {
        m_snoozeAt.clear();
        m_lastFiredKey = QStringLiteral("snooze@") + stamp;
        return m_snoozeLabel.isEmpty() ? QStringLiteral("Alarm (snoozed)")
                                       : m_snoozeLabel + QStringLiteral(" (snoozed)");
    }
    const QString hhmm = now.toString(QStringLiteral("HH:mm"));
    for (const QVariant& v : m_alarms) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("enabled")).toBool()) continue;
        if (m.value(QStringLiteral("time")).toString() != hhmm) continue;
        if (!alarmOnDay(m, now.date().dayOfWeek())) continue;
        const QString key = m.value(QStringLiteral("id")).toString()
                          + QLatin1Char('@') + stamp;
        if (m_lastFiredKey == key) return QString();
        m_lastFiredKey = key;
        m_lastFiredId = m.value(QStringLiteral("id")).toString();
        if (m.value(QStringLiteral("days")).toString()
                == QStringLiteral("never")) {
            // One-time alarm: disable after firing (Repeat: Never).
            for (QVariant& av : m_alarms) {
                QVariantMap am = av.toMap();
                if (am.value(QStringLiteral("id")).toString()
                        == m_lastFiredId) {
                    am[QStringLiteral("enabled")] = false;
                    av = am;
                    break;
                }
            }
            persist();
        }
        const QString label = m.value(QStringLiteral("label")).toString();
        m_snoozeLabel = label;
        return label.isEmpty() ? QStringLiteral("Alarm · ") + hhmm
                               : label + QStringLiteral(" · ") + hhmm;
    }
    return QString();
}
void ClockBackend::snoozeLastAlarm() {
    const QDateTime at = QDateTime::currentDateTime().addSecs(9 * 60);
    m_snoozeAt = at.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    // Shared snooze file: if the daemon is (or becomes) running it fires
    // this even if Clock closes; dueAlarm() stays silent while it runs.
    QSaveFile f(GlassAlarm::snoozePath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{
            {QStringLiteral("alarmId"), m_lastFiredId},
            {QStringLiteral("label"), m_snoozeLabel},
            {QStringLiteral("fireAt"), at.toString(Qt::ISODate)}}).toJson());
        f.commit();
    }
}
QString ClockBackend::initialState() const {
    return QString::fromLocal8Bit(qgetenv("GLASS_CLOCK_STATE"));
}
void ClockBackend::saveTimerSeconds(int seconds) {
    if (seconds <= 0 || seconds == m_lastTimerSeconds) return;
    m_lastTimerSeconds = seconds;
    persist();
}
void ClockBackend::saveTimerSound(const QString& sound) {
    if (sound.isEmpty() || sound == m_timerSound) return;
    m_timerSound = sound;
    persist();
}

void ClockBackend::refreshDaemonStatus() {
    bool running = false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        // ListNames only: isServiceRegistered() would D-Bus-activate the
        // daemon, turning a status check into a start request.
        const QDBusMessage reply = bus.call(
            QDBusMessage::createMethodCall(
                QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("/org/freedesktop/DBus"),
                QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("ListNames")),
            QDBus::Block, 300);
        if (reply.type() == QDBusMessage::ReplyMessage
            && !reply.arguments().isEmpty())
            running = reply.arguments().first().toStringList()
                          .contains(QStringLiteral("org.glassos.AlarmDaemon"));
    }
    if (running != m_daemonRunning) {
        m_daemonRunning = running;
        emit changed();
    }
}
