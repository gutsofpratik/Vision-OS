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
//   settings.json  [{lastTimerSeconds, timerSound, alarmSound?,
//                    alarmSoundFile?, alarmVolume?, wakeFromSuspend?}]
//                    timerSound: bundled tone name or "none" (legacy
//                    display strings from before timer playback existed
//                    are normalised by timerSoundTone below)
//                    alarmSound: bundled tone name (see bundledAlarmSounds)
//                    or "none"; alarmSoundFile: custom file, wins over the
//                    bundled name; alarmVolume: 0..100 (default 80);
//                    wakeFromSuspend: bool (default true) -- daemon tries
//                    to program an RTC wake for the next alarm.
//   snooze.json    {alarmId, label, fireAt ISO} -- written by the app's
//                  Snooze button and by the daemon's notification action.
//   alarmd-state.json  daemon bookkeeping {lastRun, fired[], missed[],
//                    missedDismissed[]?, rtc{...}?}.
#include <QCoreApplication>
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

// --- Alarm sound (shared by daemon playback and Clock preview) --------
// Bundled tones are original synthesised WAVs (sounds/ in the source
// tree, installed to share/glass-clock/sounds). Names are a whitelist:
// a settings value is never used as a path, so no traversal is possible.
inline QStringList bundledAlarmSounds() {
    return {QStringLiteral("glass-dawn"), QStringLiteral("glass-chime"),
            QStringLiteral("glass-pulse")};
}
inline QString defaultAlarmSound() { return QStringLiteral("glass-dawn"); }

// Timer sound shares the bundled tones. Older builds persisted display
// strings ("Radial (Default)"/"Chime"/"Bell"/"None") for a choice that
// never actually played; map them onto the real tones so an existing
// settings.json keeps the user's pick instead of resetting it. Unknown
// or empty values fall back to the default tone. The result is always
// a bundled name or "none" -- never a path.
inline QString timerSoundTone(const QString& stored) {
    const QString s = stored.trimmed();
    if (s == QStringLiteral("none") || bundledAlarmSounds().contains(s))
        return s;
    if (s == QStringLiteral("None")) return QStringLiteral("none");
    if (s == QStringLiteral("Chime")) return QStringLiteral("glass-chime");
    if (s == QStringLiteral("Bell")) return QStringLiteral("glass-pulse");
    return defaultAlarmSound(); // "Radial (Default)" and anything unknown
}
inline bool isKnownTimerSound(const QString& stored) {
    const QString s = stored.trimmed();
    return s == QStringLiteral("none") || bundledAlarmSounds().contains(s)
        || s == QStringLiteral("None") || s == QStringLiteral("Chime")
        || s == QStringLiteral("Bell")
        || s == QStringLiteral("Radial (Default)");
}

struct AlarmSettings {
    QString soundName = defaultAlarmSound(); // bundled name or "none"
    QString soundFile;                       // custom file; wins if set
    int volume = 80;                         // 0..100
    bool wakeFromSuspend = true;
};

inline AlarmSettings loadAlarmSettings() {
    AlarmSettings s;
    QFile f(settingsPath());
    if (!f.open(QIODevice::ReadOnly)) return s;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray() || doc.array().isEmpty()) return s;
    const QJsonObject o = doc.array().first().toObject();
    const QString name = o.value(QStringLiteral("alarmSound")).toString();
    if (name == QStringLiteral("none") || bundledAlarmSounds().contains(name))
        s.soundName = name;
    s.soundFile = o.value(QStringLiteral("alarmSoundFile")).toString();
    if (o.contains(QStringLiteral("alarmVolume")))
        s.volume = qBound(0, o.value(QStringLiteral("alarmVolume")).toInt(80), 100);
    if (o.contains(QStringLiteral("wakeFromSuspend")))
        s.wakeFromSuspend = o.value(QStringLiteral("wakeFromSuspend")).toBool(true);
    return s;
}

inline QStringList alarmSoundDirs() {
    QStringList dirs;
    const QString env = QString::fromLocal8Bit(qgetenv("GLASS_ALARM_SOUND_DIR"));
    if (!env.isEmpty()) dirs << env;
    const QString exeDir = QCoreApplication::applicationDirPath();
    if (!exeDir.isEmpty()) {
        dirs << exeDir + QStringLiteral("/../share/glass-clock/sounds")
             << exeDir + QStringLiteral("/sounds");
    }
    dirs << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                + QStringLiteral("/glass-clock/sounds")
         << QStringLiteral("/usr/share/glass-clock/sounds")
         << QStringLiteral("/usr/local/share/glass-clock/sounds");
    return dirs;
}

// Resolve the file to play, or "" for intentionally silent / not found.
// Precedence: $GLASS_ALARM_SOUND (test/debug override) > custom
// alarmSoundFile > bundled tone by name > freedesktop fallback sound.
inline QString resolveAlarmSoundFile(const AlarmSettings& s, bool* silent = nullptr) {
    if (silent) *silent = false;
    const QString env = QString::fromLocal8Bit(qgetenv("GLASS_ALARM_SOUND"));
    if (!env.isEmpty() && QFileInfo::exists(env)) return env;
    if (!s.soundFile.isEmpty() && QFileInfo::exists(s.soundFile))
        return s.soundFile;
    if (s.soundName == QStringLiteral("none")) {
        if (silent) *silent = true;
        return {};
    }
    const QString name = bundledAlarmSounds().contains(s.soundName)
        ? s.soundName : defaultAlarmSound();
    for (const QString& dir : alarmSoundDirs()) {
        const QString candidate = dir + QLatin1Char('/') + name
                                + QStringLiteral(".wav");
        if (QFileInfo::exists(candidate)) return QFileInfo(candidate).absoluteFilePath();
    }
    for (const QString& candidate : {
             QStringLiteral("/usr/share/sounds/freedesktop/stereo/alarm-clock-elapsed.oga"),
             QStringLiteral("/usr/share/sounds/freedesktop/stereo/bell.oga")})
        if (QFileInfo::exists(candidate)) return candidate;
    return {};
}

struct SoundPlayerCommand {
    QString program;      // absolute path, "" = no player found
    QStringList args;
    QString name;         // paplay / pw-play / ffplay / aplay
    bool volumeApplied = false; // aplay has no volume flag
};

// First available player with the alarm volume applied where the player
// supports it (paplay 0..65536, pw-play 0..1, ffplay 0..100).
inline SoundPlayerCommand soundPlayerCommand(const QString& file, int volume) {
    const int vol = qBound(0, volume, 100);
    struct Candidate { QString name; QStringList args; bool volumeApplied; };
    const QList<Candidate> candidates{
        {QStringLiteral("paplay"),
         {QStringLiteral("--volume=%1").arg(vol * 65536 / 100), file}, true},
        {QStringLiteral("pw-play"),
         {QStringLiteral("--volume=%1").arg(vol / 100.0, 0, 'f', 2), file}, true},
        {QStringLiteral("ffplay"),
         {QStringLiteral("-nodisp"), QStringLiteral("-autoexit"),
          QStringLiteral("-loglevel"), QStringLiteral("quiet"),
          QStringLiteral("-volume"), QString::number(vol), file}, true},
        {QStringLiteral("aplay"), {QStringLiteral("-q"), file}, false}};
    for (const Candidate& c : candidates) {
        const QString exe = QStandardPaths::findExecutable(c.name);
        if (!exe.isEmpty())
            return {exe, c.args, c.name, c.volumeApplied};
    }
    return {};
}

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
