#pragma once
// Shared alarm storage for glass-clock (UI) and glass-alarmd (daemon).
// One format, one location -- the daemon reads exactly the file the app
// writes; there is no second copy to drift.
//
// Location: $XDG_DATA_HOME/GlassOS/glass-clock/ (Qt AppDataLocation for
// org "GlassOS" / app "glass-clock"; the daemon must NOT use its own
// AppDataLocation, so the path is spelled out from GenericDataLocation).
// Overrides (QA fixtures only, security batch521):
// GLASS_CLOCK_DATA_DIR, GLASS_ALARMS_FILE, GLASS_ALARM_SOUND and
// GLASS_ALARM_SOUND_DIR are honoured solely under explicit
// GLASS_CLOCK_TEST_HARNESS=1 with a canonical temp path (see
// fixtureClockPath below); production always uses the real
// data dir / bundled tones.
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
//   settings.json  [{lastTimerSeconds, timerSound, timer?,
//                    alarmSound?, alarmSoundFile?, alarmVolume?,
//                    wakeFromSuspend?}]
//                    timer: {running, finished, totalSeconds,
//                    remainingMs, endAtMs, label} -- the persisted
//                    countdown (src/timerstate.* owns the rules);
//                    the daemon rings a running timer at endAtMs
//                    even while Clock is closed.
//                    timerSound: bundled tone name or "none" (legacy
//                    display strings from before timer playback existed
//                    are normalised by timerSoundTone below)
//                    alarmSound: bundled tone name (see bundledAlarmSounds)
//                    or "none"; alarmSoundFile: custom file, wins over the
//                    bundled name; alarmVolume: 0..100 (default 80);
//                    wakeFromSuspend: bool (default true) -- daemon tries
//                    to program an RTC wake for the next alarm.
//                    sleepEnabled/sleepBedtime/sleepWakeTime/sleepDays:
//                    the Sleep Schedule (see below); sleepReminder /
//                    sleepFocus toggle its bedtime notification and
//                    Sleep Focus driving; sleepPerDay may
//                    override individual wake days ({ "6": {bedtime,
//                    wakeTime} | {off: true} }). Its wake side is one
//                    ordinary alarm record per distinct wake time (ids
//                    "sleep-wake", "sleep-wake-<day>", kind
//                    "sleep-wake"), so the daemon rings it with no
//                    special case.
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
#include <QMap>
#include <QSet>
#include <QProcessEnvironment>
#include <algorithm>
#include <QSaveFile>
#include <QStandardPaths>
#include <QString>
#include <QVariantMap>
#include <unistd.h>

namespace GlassAlarm {

// Security batch521: the data/sound env overrides above were
// honoured unconditionally by BOTH the Clock UI and the
// glass-alarmd daemon, so leaked/planted session (or user-manager)
// env could redirect alarms.json/settings.json/snooze.json/
// alarmd-state.json reads AND writes at an arbitrary directory or
// victim file (spoofed alarms ring, real ones vanish, a victim
// file is overwritten on the next save) and steer the ring sound
// at an arbitrary file/dir for the player to parse. Fixtures
// only: explicit GLASS_CLOCK_TEST_HARNESS=1 plus a canonical temp
// path (/tmp, /var/tmp, /dev/shm); a symlink escaping temp is
// refused, a not-yet-created path under a canonical temp ancestor
// is honoured (harnesses create the data dir lazily). Renumber
// guard D297 by landing order, never force.
inline QString fixtureClockPath(const QString& candidate) {
    if (candidate.isEmpty()
        || qgetenv("GLASS_CLOCK_TEST_HARNESS") != "1")
        return QString();
    const QString clean = QDir::cleanPath(
        QFileInfo(candidate).absoluteFilePath());
    QString ancestor = clean;
    QString suffix;
    while (!QFileInfo::exists(ancestor)) {
        const int slash = ancestor.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0) return QString();
        suffix = ancestor.mid(slash) + suffix;
        ancestor = ancestor.left(slash);
    }
    const QString canon = QFileInfo(ancestor).canonicalFilePath();
    if (canon == QStringLiteral("/tmp")
        || canon == QStringLiteral("/var/tmp")
        || canon == QStringLiteral("/dev/shm")
        || canon.startsWith(QStringLiteral("/tmp/"))
        || canon.startsWith(QStringLiteral("/var/tmp/"))
        || canon.startsWith(QStringLiteral("/dev/shm/")))
        return canon + suffix;
    return QString();
}
inline QString dataDir() {
    const QString overrideDir = fixtureClockPath(
        QString::fromLocal8Bit(qgetenv("GLASS_CLOCK_DATA_DIR")));
    if (!overrideDir.isEmpty()) return overrideDir;
    const QString alarmsOverride = fixtureClockPath(
        QString::fromLocal8Bit(qgetenv("GLASS_ALARMS_FILE")));
    if (!alarmsOverride.isEmpty())
        return QFileInfo(alarmsOverride).absolutePath();
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
         + QStringLiteral("/GlassOS/glass-clock");
}
inline QString alarmsPath() {
    const QString overridePath = fixtureClockPath(
        QString::fromLocal8Bit(qgetenv("GLASS_ALARMS_FILE")));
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


// The persisted countdown timer, as the daemon needs it. Stored
// data is never trusted: only a running timer with a sane total
// (1 s..1 week, matching TimerState) and a positive end counts.
struct PersistedTimer {
    bool running = false;
    int totalSeconds = 0;
    qint64 endAtMs = 0;   // epoch ms the countdown reaches zero
    QString label;
    QString soundName = defaultAlarmSound(); // timerSound, normalised
};
inline PersistedTimer loadPersistedTimer() {
    PersistedTimer out;
    QFile f(settingsPath());
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray() || doc.array().isEmpty()) return out;
    const QJsonObject o = doc.array().first().toObject();
    out.soundName = timerSoundTone(
        o.value(QStringLiteral("timerSound")).toString());
    const QJsonObject tm = o.value(QStringLiteral("timer")).toObject();
    out.totalSeconds = tm.value(QStringLiteral("totalSeconds")).toInt();
    out.endAtMs = qint64(tm.value(QStringLiteral("endAtMs")).toDouble());
    out.label = tm.value(QStringLiteral("label")).toString()
                    .trimmed().left(80);
    out.running = tm.value(QStringLiteral("running")).toBool()
        && !tm.value(QStringLiteral("finished")).toBool()
        && out.totalSeconds >= 1 && out.totalSeconds <= 7 * 24 * 3600
        && out.endAtMs > 0;
    return out;
}

// One settings.json record field as a map ("timer", "stopwatch"),
// for consumers that own their own validation (menu-bar state).
// Missing/corrupt settings read as an empty map, never junk.
inline QVariantMap loadSettingsMap(const QString& key) {
    QFile f(settingsPath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray() || doc.array().isEmpty()) return {};
    return doc.array().first().toObject().value(key)
        .toObject().toVariantMap();
}

inline QStringList alarmSoundDirs() {
    QStringList dirs;
    const QString env = fixtureClockPath(
        QString::fromLocal8Bit(qgetenv("GLASS_ALARM_SOUND_DIR")));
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
// Precedence: $GLASS_ALARM_SOUND (harness+temp fixture, batch521) > custom
// alarmSoundFile > bundled tone by name > freedesktop fallback sound.
inline QString resolveAlarmSoundFile(const AlarmSettings& s, bool* silent = nullptr) {
    if (silent) *silent = false;
    const QString env = fixtureClockPath(
        QString::fromLocal8Bit(qgetenv("GLASS_ALARM_SOUND")));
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

// Clock/alarmd helper tools are never PATH-resolved (security
// batch53): a ~/.local/bin shadow first on PATH could run
// arbitrary code in the session, fake ringing while the alarm
// stays silent (paplay), or fake RTC programming (systemctl /
// systemd-run / rtcwake). Trusted system dirs only, re-resolved
// at each call; a temp-dir fake is accepted ONLY under explicit
// GLASS_CLOCK_TEST_HARNESS=1 (harnesses cannot write /usr/bin),
// canonical path checked so a /tmp symlink to a home shadow is
// refused. Absent from trusted dirs = honest no-player /
// no-route result, never a fake ring or wake.
inline bool clockExeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
// Security batch496: the RTC wakealarm node the daemon
// reads and opens WriteOnly|Truncate (clear-then-set).
// GLASS_ALARMD_WAKEALARM was honoured verbatim with no
// gate, so a leaked session env pointing at any
// user-writable file (or a symlink to one) made the
// autostarted daemon truncate that file to a bare epoch
// when an alarm armed/cleared a wake. It is a test fake
// only: honoured solely under GLASS_CLOCK_TEST_HARNESS=1
// for a canonical regular file under a temp dir (the
// batch53 helper pattern above, so a temp symlink to a
// home/system file is refused); every other case is the
// real RTC node.
inline QString alarmdWakealarmPath() {
    const QString fallback =
        QStringLiteral("/sys/class/rtc/rtc0/wakealarm");
    if (qEnvironmentVariable("GLASS_CLOCK_TEST_HARNESS")
        != QStringLiteral("1"))
        return fallback;
    const QString env = QString::fromLocal8Bit(
        qgetenv("GLASS_ALARMD_WAKEALARM"));
    if (env.isEmpty()) return fallback;
    const QString canon = QFileInfo(env).canonicalFilePath();
    if (canon.isEmpty() || !QFileInfo(canon).isFile()
        || !clockExeIsHarnessFake(canon))
        return fallback;
    return canon;
}
inline bool clockExeIsTrusted(const QString& exe) {
    for (const char* d : {"/usr/local/sbin/", "/usr/local/bin/",
                          "/usr/sbin/", "/usr/bin/", "/sbin/", "/bin/"})
        if (exe.startsWith(QLatin1String(d))) return true;
    return false;
}
inline QString trustedClockTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_CLOCK_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (clockExeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand =
            QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
// Security batch111: pin the session runtime/bus (shell/store
// batch90/91 twin). Clock/alarmd helpers kept inherited
// XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS verbatim and never
// scrubbed DBUS_SYSTEM_BUS_ADDRESS -- a planted value steered
// paplay/pw-play audio and systemctl --user / systemd-run
// helpers at a fake session runtime/bus, and system-bus calls
// at a fake system bus. logind always creates /run/user/<uid>
// with the user bus at <runtime>/bus, so pin exactly that;
// absent canonical dir = no logind session to trust, remove
// both fail-closed (playback/helpers then fail honestly,
// never reach a planted bus).
inline void pinClockSessionBusEnv(QProcessEnvironment& env) {
    const QString runtime = QStringLiteral("/run/user/%1")
        .arg(static_cast<qulonglong>(getuid()));
    if (QFileInfo(runtime).isDir()) {
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), runtime);
        env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                   QStringLiteral("unix:path=") + runtime
                       + QStringLiteral("/bus"));
    } else {
        env.remove(QStringLiteral("XDG_RUNTIME_DIR"));
        env.remove(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
    }
}

// Child env for players/helpers: fixed trusted PATH, loader and
// shell hooks stripped, session runtime/bus pinned to the
// canonical logind session (batch111) so playback and --user
// helpers still reach the real session, never a planted one.
inline QProcessEnvironment scrubbedClockEnvironment() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR",
                            "DBUS_SYSTEM_BUS_ADDRESS"})
        env.remove(QLatin1String(key));
    pinClockSessionBusEnv(env);
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}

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
        const QString exe = trustedClockTool(c.name);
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

// Stored-state discipline (batch328): the writer only stores a
// real bool for enabled, and glass-alarmd reads it strictly
// (QJsonValue::toBool in loadAlarms). QVariant::toBool coerces
// "true"/1/"1"/2 to true, so a hand-edited or foreign
// alarms.json read as ON in the app (toggle, nextAlarm, in-app
// due check) while the daemon read it OFF and never rang with
// Clock closed. Only a real bool true is on, everywhere.
inline bool alarmEnabledValue(const QVariant& v) {
    return v.metaType().id() == QMetaType::Bool && v.toBool();
}
// Canonicalise stored alarm rows for the app: enabled becomes a
// real bool (wrong-typed reads off, matching the daemon), every
// other field -- including unknown extras -- is preserved.
inline QVariantList normalizeStoredAlarms(const QVariantList& alarms) {
    QVariantList out;
    for (const QVariant& v : alarms) {
        if (v.metaType().id() != QMetaType::QVariantMap) {
            out << v;
            continue;
        }
        QVariantMap m = v.toMap();
        m[QStringLiteral("enabled")] =
            alarmEnabledValue(m.value(QStringLiteral("enabled")));
        out << m;
    }
    return out;
}

inline bool alarmOnDay(const QString& days, int weekday) { // 1=Mon..7=Sun
    if (days.isEmpty() || days == QStringLiteral("never")) return true;
    return days.split(QLatin1Char(',')).contains(QString::number(weekday));
}

// In-app due check (Clock open, daemon absent): ids of enabled alarms
// whose HH:mm is `now`'s minute, repeat day honoured, excluding ids
// already fired this minute (firedKeys holds "id@yyyy-MM-dd HH:mm").
// Every due alarm is returned -- two alarms in the same minute both
// fire; the old single last-fired key suppressed the second.
inline QStringList dueAlarmIds(const QVariantList& alarms,
                               const QDateTime& now,
                               const QSet<QString>& firedKeys) {
    const QString hhmm = now.toString(QStringLiteral("HH:mm"));
    const QString stamp = now.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    QStringList out;
    for (const QVariant& v : alarms) {
        const QVariantMap m = v.toMap();
        const QString id = m.value(QStringLiteral("id")).toString();
        if (id.isEmpty()
            || !alarmEnabledValue(m.value(QStringLiteral("enabled"))))
            continue;
        if (m.value(QStringLiteral("time")).toString() != hhmm) continue;
        if (!alarmOnDay(m.value(QStringLiteral("days")).toString(),
                        now.date().dayOfWeek()))
            continue;
        if (firedKeys.contains(id + QLatin1Char('@') + stamp)) continue;
        out << id;
    }
    return out;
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


// --- Sleep Schedule ---------------------------------------------------
// Bedtime + Wake Up + repeat days, like the iPhone Sleep Schedule but
// in Clock's own grammar. `days` are WAKE-UP days (1=Mon..7=Sun,
// "" = every day): a 23:00 bedtime for a Monday wake-up starts Sunday
// night, and a 01:00 bedtime for a Monday wake-up starts Monday
// morning. Both fall out of one rule: bedtime instant = wake instant
// minus the in-bed duration. Individual wake days may override the
// base pair (perDay: different bedtime/wake, or off entirely -- a
// custom day outside `days` still wakes, an off day inside `days`
// does not). The wake side is real alarm records (sleepWakeAlarms)
// so glass-alarmd, snooze, missed-alarm recording and RTC wake all
// apply unchanged; there is no second firing path.
inline QString sleepWakeAlarmId() { return QStringLiteral("sleep-wake"); }
// Managed wake records: the primary group keeps the historic id,
// further wake-time groups are "sleep-wake-<first day>".
inline bool isSleepWakeAlarmId(const QString& id) {
    return id == sleepWakeAlarmId()
        || id.startsWith(QStringLiteral("sleep-wake-"));
}

struct SleepDayOverride {
    bool off = false;   // no wake this day, whatever the base says
    QTime bedtime;      // custom pair when !off
    QTime wakeTime;
    bool operator==(const SleepDayOverride& o) const {
        return off == o.off && bedtime == o.bedtime
            && wakeTime == o.wakeTime;
    }
};

struct SleepSchedule {
    bool enabled = false;
    QTime bedtime{23, 0};
    QTime wakeTime{7, 0};
    QString days = QStringLiteral("1,2,3,4,5"); // wake days; "" = daily
    QMap<int, SleepDayOverride> perDay; // keyed by wake day 1..7
    // Bedtime reminder: glass-alarmd notifies once, lead minutes
    // before bedtime (sleepReminder in settings.json, default on
    // when a schedule exists). Notification only, no sound.
    bool reminder = true;
    // Sleep Focus (sleepFocus in settings.json, default OFF --
    // turning Focus on is the user's call): glass-alarmd sets the
    // shared Focus store's active mode to "sleep" at bedtime and
    // clears it at wake-up, per sleepFocusDecision below. The
    // shell already honours that store (banners held, menu-bar
    // Focus name); Clock only drives the schedule side.
    bool focus = false;
};

// Effective times for one wake day: the override when present, else
// the base pair on base days, else off. `custom` marks an override
// so the UI can say so instead of implying the base pair applies.
struct SleepDayTimes {
    bool on = false;
    bool custom = false;
    QTime bedtime;
    QTime wakeTime;
};
inline SleepDayTimes sleepDayTimes(const SleepSchedule& s, int weekday) {
    SleepDayTimes out;
    const auto it = s.perDay.constFind(weekday);
    if (it != s.perDay.constEnd()) {
        out.custom = true;
        out.on = !it->off;
        out.bedtime = it->bedtime;
        out.wakeTime = it->wakeTime;
        return out;
    }
    out.on = s.days.isEmpty()
        || s.days.split(QLatin1Char(','))
               .contains(QString::number(weekday));
    out.bedtime = s.bedtime;
    out.wakeTime = s.wakeTime;
    return out;
}

// Canonicalise a wake-days CSV: sorted, de-duplicated, all seven -> ""
// (the alarm record convention). "never"/empty-token/out-of-range is
// rejected -- a schedule with no wake day would silently never ring.
inline bool normalizeSleepDays(const QString& csv, QString* out,
                               QString* error = nullptr) {
    const QString trimmed = csv.trimmed();
    if (trimmed.isEmpty()) { *out = QString(); return true; }
    QList<int> days;
    for (const QString& token : trimmed.split(QLatin1Char(','))) {
        bool ok = false;
        const int day = token.trimmed().toInt(&ok);
        if (!ok || day < 1 || day > 7) {
            if (error) *error = QStringLiteral(
                "Sleep schedule days must be weekdays (Mon–Sun).");
            return false;
        }
        if (!days.contains(day)) days << day;
    }
    std::sort(days.begin(), days.end());
    if (days.size() == 7) { *out = QString(); return true; }
    QStringList parts;
    for (int day : days) parts << QString::number(day);
    *out = parts.join(QLatin1Char(','));
    return true;
}

// Minutes in bed, crossing midnight; -1 for invalid/equal times
// (equal would be 0 or 24 h -- neither is a schedule).
inline int sleepDurationMinutes(const QTime& bedtime, const QTime& wakeTime) {
    if (!bedtime.isValid() || !wakeTime.isValid() || bedtime == wakeTime)
        return -1;
    int diff = bedtime.secsTo(wakeTime) / 60;
    if (diff < 0) diff += 24 * 60;
    return diff;
}

inline bool validSleepPair(const QTime& bedtime, const QTime& wakeTime,
                           QString* error = nullptr) {
    const int minutes = sleepDurationMinutes(bedtime, wakeTime);
    if (minutes < 0) {
        if (error) *error = QStringLiteral(
            "Bedtime and Wake Up must be different times (HH:mm).");
        return false;
    }
    // Outside 1–16 h the pair is almost certainly swapped or mistyped;
    // refuse rather than arm a wake alarm most of a day away.
    if (minutes < 60 || minutes > 16 * 60) {
        if (error) *error = QStringLiteral(
            "That is %1 in bed — check Bedtime and Wake Up "
            "(schedules run 1 to 16 hours).")
            .arg(QString::number(minutes / 60.0, 'f', 1));
        return false;
    }
    return true;
}

inline bool validSleepSchedule(const SleepSchedule& s,
                               QString* error = nullptr) {
    QString days;
    if (!normalizeSleepDays(s.days, &days, error)) return false;
    if (!validSleepPair(s.bedtime, s.wakeTime, error)) return false;
    for (auto it = s.perDay.constBegin(); it != s.perDay.constEnd(); ++it) {
        if (it.key() < 1 || it.key() > 7) {
            if (error) *error = QStringLiteral(
                "Sleep schedule days must be weekdays (Mon–Sun).");
            return false;
        }
        if (!it->off && !validSleepPair(it->bedtime, it->wakeTime, error))
            return false;
    }
    // A schedule whose every day is off would silently never ring.
    for (int day = 1; day <= 7; ++day)
        if (sleepDayTimes(s, day).on) return true;
    if (error) *error = QStringLiteral(
        "Every day is off — keep at least one wake-up day.");
    return false;
}

// The managed wake records for a schedule: effective wake days
// grouped by wake time (one alarm record per group, days CSV in the
// alarm convention, "" = daily). The group holding the earliest
// weekday keeps the historic "sleep-wake" id, so a schedule without
// per-day times produces exactly the one record it always did.
struct SleepWakeAlarm {
    QString id;
    QTime time;
    QString days; // CSV 1..7, "" = every day
};
inline QList<SleepWakeAlarm> sleepWakeAlarms(const SleepSchedule& s) {
    QMap<QTime, QList<int>> byTime;
    for (int day = 1; day <= 7; ++day) {
        const SleepDayTimes t = sleepDayTimes(s, day);
        if (t.on) byTime[t.wakeTime] << day;
    }
    QList<SleepWakeAlarm> out;
    for (auto it = byTime.constBegin(); it != byTime.constEnd(); ++it) {
        QStringList parts;
        for (int day : it.value()) parts << QString::number(day);
        out << SleepWakeAlarm{QString(), it.key(),
                              it.value().size() == 7
                                  ? QString()
                                  : parts.join(QLatin1Char(','))};
    }
    std::sort(out.begin(), out.end(),
              [](const SleepWakeAlarm& a, const SleepWakeAlarm& b) {
                  const int da = a.days.isEmpty()
                      ? 1 : a.days.left(1).toInt();
                  const int db = b.days.isEmpty()
                      ? 1 : b.days.left(1).toInt();
                  return da < db;
              });
    for (int i = 0; i < out.size(); ++i)
        out[i].id = i == 0
            ? sleepWakeAlarmId()
            : QStringLiteral("sleep-wake-") + out[i].days.left(1);
    return out;
}

// sleepPerDay settings JSON <-> overrides. Malformed entries are
// dropped on read (never armed); an override equal to "off" stores
// no times, so a stale pair cannot resurrect when toggled back.
inline QJsonObject sleepPerDayToJson(const SleepSchedule& s) {
    QJsonObject out;
    for (auto it = s.perDay.constBegin(); it != s.perDay.constEnd(); ++it) {
        QJsonObject entry;
        if (it->off) {
            entry[QStringLiteral("off")] = true;
        } else {
            entry[QStringLiteral("bedtime")] =
                it->bedtime.toString(QStringLiteral("HH:mm"));
            entry[QStringLiteral("wakeTime")] =
                it->wakeTime.toString(QStringLiteral("HH:mm"));
        }
        out[QString::number(it.key())] = entry;
    }
    return out;
}
inline QMap<int, SleepDayOverride> sleepPerDayFromJson(
        const QJsonValue& value) {
    QMap<int, SleepDayOverride> out;
    if (!value.isObject()) return out;
    const QJsonObject obj = value.toObject();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        bool ok = false;
        const int day = it.key().toInt(&ok);
        if (!ok || day < 1 || day > 7 || !it.value().isObject()) continue;
        const QJsonObject entry = it.value().toObject();
        SleepDayOverride o;
        o.off = entry.value(QStringLiteral("off")).toBool();
        if (!o.off) {
            o.bedtime = QTime::fromString(
                entry.value(QStringLiteral("bedtime")).toString(),
                QStringLiteral("HH:mm"));
            o.wakeTime = QTime::fromString(
                entry.value(QStringLiteral("wakeTime")).toString(),
                QStringLiteral("HH:mm"));
            if (!validSleepPair(o.bedtime, o.wakeTime)) continue;
        }
        out.insert(day, o);
    }
    return out;
}

inline QString sleepDurationLabel(int minutes) {
    if (minutes < 0) return QString();
    const int h = minutes / 60, m = minutes % 60;
    if (m == 0) return QStringLiteral("%1 hr").arg(h);
    if (h == 0) return QStringLiteral("%1 min").arg(m);
    return QStringLiteral("%1 hr %2 min").arg(h).arg(m);
}

// First wake instant strictly after `from` (invalid if the schedule
// itself is invalid; `enabled` is the caller's gate, not checked here
// so the UI can preview a schedule before it is switched on).
inline QDateTime nextSleepWake(const SleepSchedule& s, const QDateTime& from) {
    if (!validSleepSchedule(s)) return {};
    for (int add = 0; add < 8; ++add) {
        const QDate date = from.date().addDays(add);
        const SleepDayTimes t = sleepDayTimes(s, date.dayOfWeek());
        if (!t.on) continue;
        const QDateTime when(date, t.wakeTime);
        if (when > from) return when;
    }
    return {};
}

// First bedtime instant strictly after `from`: each wake occurrence
// minus the in-bed duration (this is what puts a 23:00 bedtime on the
// evening before its wake day). While already in the sleep window
// this returns the NEXT night's bedtime, never one in the past.
inline QDateTime nextSleepBedtime(const SleepSchedule& s,
                                  const QDateTime& from) {
    if (!validSleepSchedule(s)) return {};
    QDateTime best;
    for (int add = -1; add < 9; ++add) {
        const QDate date = from.date().addDays(add);
        const SleepDayTimes t = sleepDayTimes(s, date.dayOfWeek());
        if (!t.on) continue;
        const int minutes = sleepDurationMinutes(t.bedtime, t.wakeTime);
        const QDateTime bed = QDateTime(date, t.wakeTime)
                                  .addSecs(-qint64(minutes) * 60);
        if (bed > from && (!best.isValid() || bed < best)) best = bed;
    }
    return best;
}

// True when `at` falls inside a scheduled sleep window
// (bedtime <= at < wake-up).
inline bool inSleepWindow(const SleepSchedule& s, const QDateTime& at) {
    if (!s.enabled || !validSleepSchedule(s)) return false;
    for (int add = 0; add < 2; ++add) {
        const QDate date = at.date().addDays(add);
        const SleepDayTimes t = sleepDayTimes(s, date.dayOfWeek());
        if (!t.on) continue;
        const int minutes = sleepDurationMinutes(t.bedtime, t.wakeTime);
        const QDateTime wake(date, t.wakeTime);
        const QDateTime bed = wake.addSecs(-qint64(minutes) * 60);
        if (at >= bed && at < wake) return true;
    }
    return false;
}

// Minutes before bedtime the reminder notification lands.
inline int bedtimeReminderLeadMinutes() { return 30; }

// Most recent bedtime instant at or before `at` (invalid if the
// schedule itself is invalid).
inline QDateTime previousSleepBedtime(const SleepSchedule& s,
                                      const QDateTime& at) {
    if (!validSleepSchedule(s)) return {};
    QDateTime best;
    for (int add = -1; add < 2; ++add) {
        const QDate date = at.date().addDays(add);
        const SleepDayTimes t = sleepDayTimes(s, date.dayOfWeek());
        if (!t.on) continue;
        const int minutes = sleepDurationMinutes(t.bedtime, t.wakeTime);
        const QDateTime bed = QDateTime(date, t.wakeTime)
                                  .addSecs(-qint64(minutes) * 60);
        if (bed <= at && (!best.isValid() || bed > best)) best = bed;
    }
    return best;
}

// Bedtime instant whose reminder is due at `now`: the reminder
// window is [bedtime - lead, bedtime). After bedtime the reminder
// is pointless (the user is meant to be in bed), so a daemon that
// was asleep through the window stays silent rather than nagging
// late. Invalid when nothing is due or the reminder is off.
inline QDateTime bedtimeReminderDue(const SleepSchedule& s,
                                    const QDateTime& now) {
    if (!s.enabled || !s.reminder) return {};
    const QDateTime bed = nextSleepBedtime(s, now.addSecs(-1));
    if (!bed.isValid()) return {};
    const QDateTime remindAt =
        bed.addSecs(-qint64(bedtimeReminderLeadMinutes()) * 60);
    return (now >= remindAt && now < bed) ? bed : QDateTime();
}

// Next reminder instant strictly after `from` (for arming the
// daemon timer); invalid when the schedule/reminder is off.
inline QDateTime nextBedtimeReminder(const SleepSchedule& s,
                                     const QDateTime& from) {
    if (!s.enabled || !s.reminder) return {};
    const QDateTime bed = nextSleepBedtime(
        s, from.addSecs(qint64(bedtimeReminderLeadMinutes()) * 60));
    if (!bed.isValid()) return {};
    return bed.addSecs(-qint64(bedtimeReminderLeadMinutes()) * 60);
}

// --- Sleep Focus ------------------------------------------------------
// Pure decision for driving the shared Focus store
// (GlassOS/glass-ui.conf, read live by the shell) from the Sleep
// Schedule. The daemon applies the writes; this function owns the
// rules so the harness can pin them without a session:
//
//  * In the sleep window with no Focus on: turn "sleep" on and
//    record ownership of this window (its bedtime, ISO).
//  * At/after wake-up (or schedule/Focus switched off): clear
//    "sleep" ONLY if we own it -- a Sleep Focus the user turned
//    on by hand is theirs and is never cleared or adopted.
//  * Another Focus mode already on at bedtime: leave it, and
//    suppress this window so a later manual switch-off does not
//    get overridden by Sleep starting late.
//  * User turns our Sleep off (or switches mode) mid-window:
//    that is an override -- suppress the rest of the window
//    instead of fighting them on the next tick.
//  * The shell's manualOverrideUntil (user just turned Focus
//    off) delays enabling until it expires, mirroring how the
//    shell treats its own scheduled modes; it does not suppress
//    the whole night.
// Ownership/suppression live in the same shared store
// (focus/sleepClockOwnedWindow / focus/sleepClockSuppressedWindow)
// so a daemon restart mid-window neither re-fights an override
// nor forgets to clear at wake-up.
struct SleepFocusDecision {
    bool writeActiveMode = false;
    QString activeMode;       // value to write when writeActiveMode
    bool writeOwnedWindow = false;
    QString ownedWindow;      // ISO bedtime, "" = not ours
    bool writeSuppressedWindow = false;
    QString suppressedWindow; // ISO bedtime, "" = none
    QString reason;           // for the daemon log; "" = no-op
};
inline SleepFocusDecision sleepFocusDecision(
        const SleepSchedule& s, const QDateTime& now,
        const QString& activeMode, const QString& ownedWindow,
        const QString& suppressedWindow,
        const QDateTime& manualOverrideUntil) {
    SleepFocusDecision d;
    const bool inWindow = s.enabled && s.focus && inSleepWindow(s, now);
    if (!inWindow) {
        if (!ownedWindow.isEmpty()) {
            if (activeMode == QStringLiteral("sleep")) {
                d.writeActiveMode = true;
                d.activeMode = QString();
                d.reason = QStringLiteral(
                    "sleep window over (or Sleep Focus off): "
                    "clearing Sleep Focus we turned on");
            } else {
                d.reason = QStringLiteral(
                    "releasing Sleep Focus ownership (mode is now "
                    "'%1', left as the user set it)").arg(activeMode);
            }
            d.writeOwnedWindow = true;
            d.ownedWindow = QString();
        }
        if (!suppressedWindow.isEmpty()
                && QDateTime::fromString(suppressedWindow, Qt::ISODate)
                       < now) {
            d.writeSuppressedWindow = true;
            d.suppressedWindow = QString();
            if (d.reason.isEmpty())
                d.reason = QStringLiteral(
                    "clearing stale Sleep Focus suppression");
        }
        return d;
    }
    const QString window = previousSleepBedtime(s, now)
                               .toString(Qt::ISODate);
    if (suppressedWindow == window) return d; // user override stands
    if (activeMode == QStringLiteral("sleep"))
        return d; // ours already, or the user's own -- either way, on
    if (!activeMode.isEmpty()) {
        d.writeSuppressedWindow = true;
        d.suppressedWindow = window;
        if (!ownedWindow.isEmpty()) {
            d.writeOwnedWindow = true;
            d.ownedWindow = QString();
        }
        d.reason = QStringLiteral(
            "Focus '%1' already on at bedtime; Sleep Focus "
            "stays out of its way tonight").arg(activeMode);
        return d;
    }
    if (ownedWindow == window) {
        // We turned it on and it is off again: the user did that.
        d.writeSuppressedWindow = true;
        d.suppressedWindow = window;
        d.writeOwnedWindow = true;
        d.ownedWindow = QString();
        d.reason = QStringLiteral(
            "Sleep Focus turned off by hand; not re-enabling "
            "tonight");
        return d;
    }
    if (manualOverrideUntil.isValid() && now < manualOverrideUntil)
        return d; // just turned Focus off; retry after the override
    d.writeActiveMode = true;
    d.activeMode = QStringLiteral("sleep");
    d.writeOwnedWindow = true;
    d.ownedWindow = window;
    if (!suppressedWindow.isEmpty()) {
        d.writeSuppressedWindow = true;
        d.suppressedWindow = QString();
    }
    d.reason = QStringLiteral("bedtime: turning Sleep Focus on");
    return d;
}

// Sleep Schedule from settings.json, for the daemon (the app loads
// the same fields its own way and reconciles the wake alarm).
// Malformed fields keep defaults; enabled only survives when the
// whole schedule validates, so a nonsense file never notifies.
inline SleepSchedule loadSleepSchedule() {
    SleepSchedule s;
    QFile f(settingsPath());
    if (!f.open(QIODevice::ReadOnly)) return s;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray() || doc.array().isEmpty()) return s;
    const QJsonObject o = doc.array().first().toObject();
    s.enabled = o.value(QStringLiteral("sleepEnabled")).toBool();
    const QTime bed = QTime::fromString(
        o.value(QStringLiteral("sleepBedtime")).toString(),
        QStringLiteral("HH:mm"));
    if (bed.isValid()) s.bedtime = bed;
    const QTime wake = QTime::fromString(
        o.value(QStringLiteral("sleepWakeTime")).toString(),
        QStringLiteral("HH:mm"));
    if (wake.isValid()) s.wakeTime = wake;
    QString days;
    if (o.contains(QStringLiteral("sleepDays"))
        && normalizeSleepDays(
               o.value(QStringLiteral("sleepDays")).toString(), &days))
        s.days = days;
    if (o.contains(QStringLiteral("sleepReminder")))
        s.reminder = o.value(QStringLiteral("sleepReminder")).toBool(true);
    s.focus = o.value(QStringLiteral("sleepFocus")).toBool(false);
    s.perDay = sleepPerDayFromJson(o.value(QStringLiteral("sleepPerDay")));
    if (!validSleepSchedule(s)) s.enabled = false;
    return s;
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
