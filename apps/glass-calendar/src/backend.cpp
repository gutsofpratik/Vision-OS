#include "backend.h"
#include <QDate>
#include <QDateTime>
#include <QTime>
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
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
const QStringList& colors() {
    static const QStringList c{QStringLiteral("blue"), QStringLiteral("violet"),
        QStringLiteral("green"), QStringLiteral("orange"),
        QStringLiteral("red"), QStringLiteral("teal")};
    return c;
}
// Fill fields older builds did not write, so QML can trust the shape.
QVariantMap normalize(QVariantMap m) {
    if (!colors().contains(m.value(QStringLiteral("color")).toString()))
        m[QStringLiteral("color")] = QStringLiteral("blue");
    const QString time = m.value(QStringLiteral("time")).toString();
    if (!m.contains(QStringLiteral("endTime"))) {
        QTime t = QTime::fromString(time, QStringLiteral("HH:mm"));
        // Clamp at 23:59: QTime::addSecs wraps past midnight (23:30 -> 00:30).
        m[QStringLiteral("endTime")] = t.isValid()
            ? (t >= QTime(23, 0) ? QStringLiteral("23:59")
                                  : t.addSecs(3600).toString(QStringLiteral("HH:mm")))
            : QString();
    }
    if (!m.contains(QStringLiteral("location"))) m[QStringLiteral("location")] = QString();
    m[QStringLiteral("allDay")] = time.isEmpty();
    return m;
}
bool eventLess(const QVariant& a, const QVariant& b) {
    const QVariantMap ma = a.toMap(), mb = b.toMap();
    const QString da = ma.value(QStringLiteral("date")).toString();
    const QString db = mb.value(QStringLiteral("date")).toString();
    if (da != db) return da < db;
    const QString ta = ma.value(QStringLiteral("time")).toString();
    const QString tb = mb.value(QStringLiteral("time")).toString();
    if (ta.isEmpty() != tb.isEmpty()) return ta.isEmpty(); // all-day first
    if (ta != tb) return ta < tb;
    return ma.value(QStringLiteral("title")).toString().toLower()
         < mb.value(QStringLiteral("title")).toString().toLower();
}
} // namespace

CalendarBackend::CalendarBackend(QObject* parent) : QObject(parent) {
    for (const QVariant& v : loadList(QStringLiteral("events.json")))
        m_events << normalize(v.toMap());
    std::sort(m_events.begin(), m_events.end(), eventLess);
}
QString CalendarBackend::today() const { return QDate::currentDate().toString(Qt::ISODate); }
QString CalendarBackend::nowTime() const {
    return QTime::currentTime().toString(QStringLiteral("HH:mm"));
}
QString CalendarBackend::initialState() const {
    return QString::fromLocal8Bit(qgetenv("GLASS_CAL_STATE"));
}
void CalendarBackend::persist() {
    std::sort(m_events.begin(), m_events.end(), eventLess);
    m_error = saveList(QStringLiteral("events.json"), m_events)
        ? QString() : QStringLiteral("Could not write events.json in the app data folder.");
    emit changed();
}
QVariantMap CalendarBackend::monthInfo(int year, int month) const {
    QDate first(year, month, 1);
    if (!first.isValid()) return {};
    return {{QStringLiteral("days"), first.daysInMonth()},
            {QStringLiteral("firstWeekday"), first.dayOfWeek()},
            {QStringLiteral("label"), first.toString(QStringLiteral("MMMM yyyy"))}};
}
QString CalendarBackend::monthLabel(int year, int month) const {
    const QDate first(year, month, 1);
    return first.isValid() ? first.toString(QStringLiteral("MMMM yyyy")) : QString();
}
int CalendarBackend::daysInMonth(int year, int month) const {
    const QDate first(year, month, 1);
    return first.isValid() ? first.daysInMonth() : 30;
}
QVariantList CalendarBackend::monthGrid(int year, int month) const {
    QDate first(year, month, 1);
    if (!first.isValid()) return {};
    const QDate start = first.addDays(-(first.dayOfWeek() - 1)); // Monday
    const QDate todayDate = QDate::currentDate();
    QVariantList out;
    for (int i = 0; i < 42; ++i) {
        const QDate d = start.addDays(i);
        out << QVariantMap{{QStringLiteral("date"), d.toString(Qt::ISODate)},
            {QStringLiteral("day"), d.day()},
            {QStringLiteral("inMonth"), d.month() == month},
            {QStringLiteral("isToday"), d == todayDate},
            {QStringLiteral("weekday"), d.dayOfWeek()}};
    }
    return out;
}
QVariantList CalendarBackend::weekDates(const QString& date) const {
    QDate d = QDate::fromString(date, Qt::ISODate);
    if (!d.isValid()) d = QDate::currentDate();
    const QDate monday = d.addDays(-(d.dayOfWeek() - 1));
    const QDate todayDate = QDate::currentDate();
    QVariantList out;
    for (int i = 0; i < 7; ++i) {
        const QDate day = monday.addDays(i);
        out << QVariantMap{{QStringLiteral("date"), day.toString(Qt::ISODate)},
            {QStringLiteral("day"), day.day()},
            {QStringLiteral("weekdayName"), day.toString(QStringLiteral("ddd"))},
            {QStringLiteral("isToday"), day == todayDate}};
    }
    return out;
}
QString CalendarBackend::addDays(const QString& date, int days) const {
    const QDate d = QDate::fromString(date, Qt::ISODate);
    return d.isValid() ? d.addDays(days).toString(Qt::ISODate) : date;
}
QString CalendarBackend::dateLabel(const QString& date, const QString& format) const {
    const QDate d = QDate::fromString(date, Qt::ISODate);
    return d.isValid() ? d.toString(format) : date;
}
QVariantList CalendarBackend::eventsOn(const QString& date) const {
    QVariantList out;
    for (const QVariant& v : m_events)
        if (v.toMap().value(QStringLiteral("date")).toString() == date) out << v;
    return out; // m_events is kept sorted
}
QVariantList CalendarBackend::eventsInRange(const QString& from, const QString& to) const {
    QVariantList out;
    for (const QVariant& v : m_events) {
        const QString d = v.toMap().value(QStringLiteral("date")).toString();
        if (d >= from && d <= to) out << v;
    }
    return out;
}
QVariantList CalendarBackend::upcoming(const QString& fromDate, int limit) const {
    QVariantList out;
    for (const QVariant& v : m_events) {
        if (v.toMap().value(QStringLiteral("date")).toString() >= fromDate) out << v;
        if (limit > 0 && out.size() >= limit) break;
    }
    return out;
}
QVariantList CalendarBackend::search(const QString& query) const {
    const QString q = query.trimmed();
    if (q.isEmpty()) return {};
    QVariantList out;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("title")).toString().contains(q, Qt::CaseInsensitive)
         || m.value(QStringLiteral("location")).toString().contains(q, Qt::CaseInsensitive)
         || m.value(QStringLiteral("notes")).toString().contains(q, Qt::CaseInsensitive))
            out << v;
        if (out.size() >= 30) break;
    }
    return out;
}
bool CalendarBackend::hasEvents(const QString& date) const { return !eventsOn(date).isEmpty(); }

bool CalendarBackend::validate(const QString& title, const QString& date,
                               const QString& time, const QString& endTime,
                               QVariantMap& fields) {
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the event a title."); emit changed(); return false;
    }
    if (!QDate::fromString(date, Qt::ISODate).isValid()) {
        m_error = QStringLiteral("That date is not valid (use YYYY-MM-DD).");
        emit changed(); return false;
    }
    const QString t = time.trimmed(), e = endTime.trimmed();
    QTime start, end;
    if (!t.isEmpty()) {
        start = QTime::fromString(t, QStringLiteral("HH:mm"));
        if (!start.isValid()) {
            m_error = QStringLiteral("Start time must look like 09:30.");
            emit changed(); return false;
        }
    }
    if (!e.isEmpty()) {
        end = QTime::fromString(e, QStringLiteral("HH:mm"));
        if (!end.isValid() || start.isValid() == false || end <= start) {
            m_error = QStringLiteral("End time must be after the start (like 10:30).");
            emit changed(); return false;
        }
    }
    if (start.isValid() && !end.isValid())
        end = start >= QTime(23, 0) ? QTime(23, 59) : start.addSecs(3600);
    fields[QStringLiteral("title")] = title.trimmed();
    fields[QStringLiteral("date")] = date;
    fields[QStringLiteral("time")] = start.isValid()
        ? start.toString(QStringLiteral("HH:mm")) : QString();
    fields[QStringLiteral("endTime")] = end.isValid()
        ? end.toString(QStringLiteral("HH:mm")) : QString();
    fields[QStringLiteral("allDay")] = !start.isValid();
    return true;
}
QString CalendarBackend::addEvent(const QString& title, const QString& date,
                                  const QString& time, const QString& endTime,
                                  const QString& location, const QString& notes,
                                  const QString& color) {
    QVariantMap m;
    if (!validate(title, date, time, endTime, m)) return QString();
    const QString now = QDateTime::currentDateTime().toString(Qt::ISODate);
    m[QStringLiteral("id")] = newId();
    m[QStringLiteral("location")] = location.trimmed();
    m[QStringLiteral("notes")] = notes.trimmed();
    m[QStringLiteral("color")] = colors().contains(color) ? color : QStringLiteral("blue");
    m[QStringLiteral("created")] = now;
    m[QStringLiteral("updated")] = now;
    m_events << m;
    persist();
    return m_error.isEmpty() ? m.value(QStringLiteral("id")).toString() : QString();
}
bool CalendarBackend::updateEvent(const QString& id, const QString& title,
                                  const QString& date, const QString& time,
                                  const QString& endTime, const QString& location,
                                  const QString& notes, const QString& color) {
    QVariantMap fields;
    if (!validate(title, date, time, endTime, fields)) return false;
    for (QVariant& v : m_events) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        for (auto it = fields.constBegin(); it != fields.constEnd(); ++it)
            m[it.key()] = it.value();
        m[QStringLiteral("location")] = location.trimmed();
        m[QStringLiteral("notes")] = notes.trimmed();
        m[QStringLiteral("color")] = colors().contains(color) ? color : QStringLiteral("blue");
        m[QStringLiteral("updated")] =
            QDateTime::currentDateTime().toString(Qt::ISODate);
        v = m;
        persist();
        return m_error.isEmpty();
    }
    m_error = QStringLiteral("That event no longer exists."); emit changed();
    return false;
}
void CalendarBackend::removeEvent(const QString& id) {
    for (int i = 0; i < m_events.size(); ++i)
        if (m_events[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_events.removeAt(i); break;
        }
    persist();
}
