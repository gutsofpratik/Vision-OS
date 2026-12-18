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
