#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Local events persisted as JSON in AppDataLocation. No CalDAV yet:
// sync is an honest gap, nothing is seeded or faked.
//
// Event map fields: id, title, date (ISO), time / endTime ("HH:MM",
// empty = all day), location, notes, color (blue|violet|green|orange|
// red|teal — the local "calendars"), allDay, created, updated.
class CalendarBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Calendar)
    QML_SINGLETON
    Q_PROPERTY(QVariantList events READ events NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString today READ today CONSTANT)
public:
    explicit CalendarBackend(QObject* parent = nullptr);
    QVariantList events() const { return m_events; }
    QString error() const { return m_error; }
    QString today() const;

    // Grid helpers so QML never reimplements calendar maths.
    Q_INVOKABLE QVariantMap monthInfo(int year, int month) const; // days, firstWeekday(1=Mon), label
    Q_INVOKABLE QString monthLabel(int year, int month) const;
    Q_INVOKABLE int daysInMonth(int year, int month) const;
    // 42 cells (6 weeks, Monday-first) incl. adjacent-month days:
    // {date, day, inMonth, isToday, weekday}
    Q_INVOKABLE QVariantList monthGrid(int year, int month) const;
    // Monday..Sunday of the week containing `date`:
    // {date, day, weekdayName, isToday}
    Q_INVOKABLE QVariantList weekDates(const QString& date) const;
    Q_INVOKABLE QString addDays(const QString& date, int days) const;
    Q_INVOKABLE QString dateLabel(const QString& date, const QString& format) const;
    Q_INVOKABLE QString nowTime() const; // "HH:MM", for the week/day now-line
    // QA hook: GLASS_CAL_STATE env (month|calendars|invitations|day|
    // context|event|reminder|year) for screenshot states; empty normally.
    Q_INVOKABLE QString initialState() const;

    Q_INVOKABLE QVariantList eventsOn(const QString& date) const; // all-day first, then by time
    Q_INVOKABLE QVariantList eventsInRange(const QString& from, const QString& to) const;
    Q_INVOKABLE QVariantList upcoming(const QString& fromDate, int limit) const;
    Q_INVOKABLE QVariantList search(const QString& query) const;
    Q_INVOKABLE bool hasEvents(const QString& date) const;

    // Returns the new id, or "" with `error` set. Empty time = all day;
    // empty endTime with a start defaults to +1 hour.
    Q_INVOKABLE QString addEvent(const QString& title, const QString& date,
                                 const QString& time, const QString& endTime,
                                 const QString& location, const QString& notes,
                                 const QString& color);
    Q_INVOKABLE bool updateEvent(const QString& id, const QString& title,
                                 const QString& date, const QString& time,
                                 const QString& endTime, const QString& location,
                                 const QString& notes, const QString& color);
    Q_INVOKABLE void removeEvent(const QString& id);
signals: void changed();
private:
    bool validate(const QString& title, const QString& date, const QString& time,
                  const QString& endTime, QVariantMap& fields);
    void persist();
    QVariantList m_events; QString m_error;
};
