#pragma once
// Shared alarm storage for glass-clock (UI) and glass-alarmd (daemon).
// One format, one location -- the daemon reads exactly the file the app
// writes; there is no second copy to drift.
//
// Location: $XDG_DATA_HOME/GlassOS/glass-clock/ (Qt AppDataLocation for
// org "GlassOS" / app "glass-clock"; the daemon must NOT use its own
// AppDataLocation, so the path is spelled out from GenericDataLocation).
// Overrides (tests / debugging): GLASS_CLOCK_DATA_DIR, GLASS_ALARMS_FILE.
//
// alarms.json: JSON array of alarm records:
//   {id, time "HH:mm", label, enabled, days, armedAt?}
//   days: "" = every day, "never" = one-time, else CSV of 1=Mon..7=Sun.
//   armedAt: ISO timestamp of the last add/edit/enable (optional, added
//   2026-12-18; absent in older files). The daemon uses it so an alarm
//   created/edited to a time already past today does not fire at once.
// Unknown extra fields are preserved verbatim on every rewrite.
//
// Sibling files in the same directory:
//   settings.json  [{lastTimerSeconds, timerSound, alarmSoundFile?}]
//   snooze.json    {alarmId, label, fireAt ISO} -- written by the app's
//                  Snooze button and by the daemon's notification action.
//   alarmd-state.json  daemon bookkeeping {lastRun, fired[], missed[]}.
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QSaveFile>
#include <QStandardPaths>
#include <QString>

namespace GlassAlarm {

inline QString dataDir() {
    const QString overrideDir = QString::fromLocal8Bit(qgetenv("GLASS_CLOCK_DATA_DIR"));
    if (!overrideDir.isEmpty()) return overrideDir;
    const QString alarmsOverride = QString::fromLocal8Bit(qgetenv("GLASS_ALARMS_FILE"));
    if (!alarmsOverride.isEmpty()) return QFileInfo(alarmsOverride).absolutePath();
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
         + QStringLiteral("/GlassOS/glass-clock");
}
inline QString alarmsPath() {
    const QString overridePath = QString::fromLocal8Bit(qgetenv("GLASS_ALARMS_FILE"));
    return overridePath.isEmpty() ? dataDir() + QStringLiteral("/alarms.json")
                                  : overridePath;
}
inline QString settingsPath() { return dataDir() + QStringLiteral("/settings.json"); }
inline QString snoozePath()   { return dataDir() + QStringLiteral("/snooze.json"); }
inline QString statePath()    { return dataDir() + QStringLiteral("/alarmd-state.json"); }

struct Alarm {
    QString id;
    QTime time;                 // invalid if the record is malformed
    QString label;
    bool enabled = false;
    QString days;               // "" | "never" | CSV 1..7
    QDateTime armedAt;          // invalid for pre-armedAt records
    QJsonObject raw;            // original record, extra fields preserved
    bool isValid() const { return !id.isEmpty() && time.isValid(); }
};

inline bool alarmOnDay(const QString& days, int weekday) { // 1=Mon..7=Sun
    if (days.isEmpty() || days == QStringLiteral("never")) return true;
    return days.split(QLatin1Char(',')).contains(QString::number(weekday));
}

// First occurrence strictly after `from` (invalid if none in 8 days,
// which cannot happen for a valid record). Repeat days honoured.
inline QDateTime nextOccurrence(const Alarm& a, const QDateTime& from) {
    if (!a.isValid() || !a.enabled) return {};
    for (int add = 0; add < 8; ++add) {
        const QDate date = from.date().addDays(add);
        if (!alarmOnDay(a.days, date.dayOfWeek())) continue;
        const QDateTime when(date, a.time);
        if (when > from) return when;
    }
    return {};
}

// Most recent occurrence at or before `at` (invalid if none in 8 days).
inline QDateTime previousOccurrence(const Alarm& a, const QDateTime& at) {
    if (!a.isValid() || !a.enabled) return {};
    for (int sub = 0; sub < 8; ++sub) {
        const QDate date = at.date().addDays(-sub);
        if (!alarmOnDay(a.days, date.dayOfWeek())) continue;
        const QDateTime when(date, a.time);
        if (when <= at) return when;
    }
    return {};
}

inline QString occurrenceKey(const QString& id, const QDateTime& when) {
    return id + QLatin1Char('@') + when.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

// Returns false only on a parse error (missing file = empty list, true).
inline bool loadAlarms(const QString& path, QList<Alarm>& out, QString* error = nullptr) {
    out.clear();
    QFile f(path);
    if (!f.exists()) return true;
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot open ") + path;
        return false;
    }
    const QByteArray raw = f.readAll();
    if (raw.trimmed().isEmpty()) return true;
    QJsonParseError e;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) {
        if (error) *error = QStringLiteral("alarms file is not a JSON array: ")
                          + e.errorString();
        return false; // caller keeps its previous list; never overwrite blindly
    }
    for (const QJsonValue& v : doc.array()) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        Alarm a;
        a.raw = o;
        a.id = o.value(QStringLiteral("id")).toString();
        a.time = QTime::fromString(o.value(QStringLiteral("time")).toString(),
                                   QStringLiteral("HH:mm"));
        a.label = o.value(QStringLiteral("label")).toString();
        a.enabled = o.value(QStringLiteral("enabled")).toBool();
        a.days = o.value(QStringLiteral("days")).toString();
        a.armedAt = QDateTime::fromString(
            o.value(QStringLiteral("armedAt")).toString(), Qt::ISODate);
        out << a;
    }
    return true;
}

// Atomic rewrite (QSaveFile). Each record's raw object is written back
// with the known fields synced, so unknown fields survive.
inline bool saveAlarms(const QString& path, const QList<Alarm>& alarms) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonArray arr;
    for (const Alarm& a : alarms) {
        QJsonObject o = a.raw;
        o[QStringLiteral("id")] = a.id;
        o[QStringLiteral("time")] = a.time.toString(QStringLiteral("HH:mm"));
        o[QStringLiteral("label")] = a.label;
        o[QStringLiteral("enabled")] = a.enabled;
        o[QStringLiteral("days")] = a.days;
        if (a.armedAt.isValid())
            o[QStringLiteral("armedAt")] = a.armedAt.toString(Qt::ISODate);
        arr << o;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(arr).toJson());
    return f.commit();
}

} // namespace GlassAlarm
