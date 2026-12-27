#include "backend.h"
#include "alarmstore.h"
#include "timerrecents.h"
#include "stopwatchstate.h"
#include "timerstate.h"
#include "menubarstate.h"
#include "worldclock.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QTimer>
#include <QTimeZone>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
#include <QSet>
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace {
QString dataFile(const QString& name) {
    // Shared with glass-alarmd (alarmstore.h): same directory the daemon
    // watches. Identical to AppDataLocation for GlassOS/glass-clock.
    const QString dir = GlassAlarm::dataDir();
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QString nowIso() { return QDateTime::currentDateTime().toString(Qt::ISODate); }
// Alarms/zones/settings never need more than this (batch396).
constexpr qint64 kMaxClockStoreBytes = 4 * 1024 * 1024;
// Bounded regular-file-only read of a Clock store: a planted FIFO
// must not block the constructor's open, a symlink to /dev/zero
// must not stream forever, and a huge store must not be read
// whole into memory. O_NONBLOCK makes the FIFO open return so
// fstat can refuse it; the size cap is checked on the fd and
// again while reading (swap/growth-proof). *moveAside is set
// only for a regular file that is oversize/unreadable, so the
// caller can preserve it as .corrupt-*; a FIFO/device/symlink to
// one is left exactly in place, never renamed or followed.
bool readBoundedList(const QString& path, QByteArray* out,
                     bool* moveAside) {
    *moveAside = false;
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return false;
    }
    if (st.st_size > kMaxClockStoreBytes) {
        ::close(fd);
        *moveAside = true;
        return false;
    }
    QByteArray data;
    bool ok = true;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxClockStoreBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (!ok) {
        *moveAside = true;
        return false;
    }
    *out = data;
    return true;
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    QByteArray raw;
    bool moveAside = false;
    // First run (missing) or non-regular store: no rows, and the
    // app still opens (batch396). A regular oversize/unreadable
    // store is moved aside below, never destroyed by a later save.
    if (!readBoundedList(path, &raw, &moveAside)) {
        if (moveAside)
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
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
QByteArray serializeStore(const QVariantList& list) {
    return QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
}
bool storeFits(const QVariantList& list) {
    return serializeStore(list).size() <= kMaxClockStoreBytes;
}
bool saveList(const QString& name, const QVariantList& list) {
    // Backend batch1158 (clock1158): never persist a store the
    // loader would refuse whole. readBoundedList caps each
    // store at kMaxClockStoreBytes and moves an oversize one
    // aside as .corrupt-*, but saveList wrote unbounded -- one
    // pasted 5 MiB alarm label saved "successfully" and every
    // alarm vanished on the next launch. Refuse before
    // touching the file so the previous store stays byte-exact.
    const QByteArray bytes = serializeStore(list);
    if (bytes.size() > kMaxClockStoreBytes) return false;
    // Atomic replace: a crash/power loss mid-write keeps the old file.
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    // A short write (full disk / size limit) must never rename
    // the truncated temp over the store and report success.
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        return false;
    }
    return f.commit();
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

bool alarmOnDay(const QVariantMap& m, int weekday) { // 1=Mon..7=Sun
    const QString days = m.value(QStringLiteral("days")).toString();
    if (days.isEmpty() || days == QStringLiteral("never")) return true;
    return days.split(QLatin1Char(',')).contains(QString::number(weekday));
}
} // namespace

ClockBackend::ClockBackend(QObject* parent) : QObject(parent) {
    m_monotonic.start();
    // Blocking D-Bus ListNames (300 ms worst case) must not
    // delay first paint; daemon state lands right after.
    QTimer::singleShot(0, this,
                       &ClockBackend::refreshDaemonStatus);
    // Wrong-typed stored enabled reads off, as glass-alarmd
    // reads it (batch328); persist() then writes it canonically.
    m_alarms = GlassAlarm::normalizeStoredAlarms(
        loadList(QStringLiteral("alarms.json")));
    for (const QVariant& v : loadList(QStringLiteral("zones.json"))) {
        const QString id = v.toMap().value(QStringLiteral("id")).toString();
        // Drifted ids addZone() would refuse never become rows.
        if (!id.isEmpty() && QTimeZone(id.toUtf8()).isValid()
                && !m_zones.contains(id)) m_zones << id;
    }
    const QVariantList settings = loadList(QStringLiteral("settings.json"));
    if (!settings.isEmpty()) {
        const QVariantMap s0 = settings.first().toMap();
        m_settingsExtra = s0;
        m_lastTimerSeconds = s0.value(QStringLiteral("lastTimerSeconds")).toInt();
        m_timerRecents = TimerRecents::sanitize(
            s0.value(QStringLiteral("timerRecents")).toList());
        m_stopwatch = StopwatchState::sanitize(
            s0.value(QStringLiteral("stopwatch")).toMap(),
            double(QDateTime::currentMSecsSinceEpoch()));
        if (!m_stopwatch.value(QStringLiteral("running")).toBool()
                && m_stopwatch.value(QStringLiteral("elapsedMs"))
                       .toDouble() <= 0
                && m_stopwatch.value(QStringLiteral("laps"))
                       .toList().isEmpty())
            m_stopwatch.clear();
        m_timer = TimerState::sanitize(
            s0.value(QStringLiteral("timer")).toMap(),
            double(QDateTime::currentMSecsSinceEpoch()));
        if (m_timer.value(QStringLiteral("totalSeconds")).toInt() <= 0)
            m_timer.clear();
        // Migration: a pre-recents install only stored the last
        // duration. That timer really was started, so it becomes
        // the first (unlabelled) recent instead of vanishing.
        if (m_timerRecents.isEmpty() && m_lastTimerSeconds > 0)
            m_timerRecents = TimerRecents::record(
                m_timerRecents, m_lastTimerSeconds, QString());
        const QString snd = s0.value(QStringLiteral("timerSound")).toString();
        if (!snd.isEmpty()) m_timerSound = GlassAlarm::timerSoundTone(snd);
        const GlassAlarm::AlarmSettings alarm = GlassAlarm::loadAlarmSettings();
        m_alarmSound = alarm.soundName;
        m_alarmVolume = alarm.volume;
        m_wakeFromSuspend = alarm.wakeFromSuspend;
        // Sleep Schedule fields; anything malformed keeps the defaults
        // rather than arming a nonsense wake alarm.
        GlassAlarm::SleepSchedule sleep;
        sleep.enabled = s0.value(QStringLiteral("sleepEnabled")).toBool();
        sleep.bedtime = QTime::fromString(
            s0.value(QStringLiteral("sleepBedtime")).toString(),
            QStringLiteral("HH:mm"));
        sleep.wakeTime = QTime::fromString(
            s0.value(QStringLiteral("sleepWakeTime")).toString(),
            QStringLiteral("HH:mm"));
        QString days;
        if (s0.contains(QStringLiteral("sleepDays"))
            && GlassAlarm::normalizeSleepDays(
                   s0.value(QStringLiteral("sleepDays")).toString(), &days))
            sleep.days = days;
        if (s0.contains(QStringLiteral("sleepReminder")))
            m_sleepReminder =
                s0.value(QStringLiteral("sleepReminder")).toBool();
        m_sleepFocus = s0.value(QStringLiteral("sleepFocus")).toBool();
        sleep.perDay = GlassAlarm::sleepPerDayFromJson(
            QJsonValue::fromVariant(
                s0.value(QStringLiteral("sleepPerDay"))));
        if (GlassAlarm::validSleepSchedule(sleep)) {
            m_sleepEnabled = sleep.enabled;
            m_bedtime = sleep.bedtime.toString(QStringLiteral("HH:mm"));
            m_wakeTime = sleep.wakeTime.toString(QStringLiteral("HH:mm"));
            m_sleepDays = sleep.days;
            m_sleepPerDay = sleep.perDay;
        }
    }
    reconcileSleepAlarm();
    refreshDaemonState();
    publishMenuBar(); // restored state / clear a stale item
}

void ClockBackend::persist() {
    std::stable_sort(m_alarms.begin(), m_alarms.end(),
                     [](const QVariant& a, const QVariant& b) {
                         return a.toMap().value(QStringLiteral("time")).toString()
                              < b.toMap().value(QStringLiteral("time")).toString();
                     });
    QVariantList z;
    for (const QString& id : m_zones) z << QVariantMap{{QStringLiteral("id"), id}};
    // Start from the loaded settings record so fields owned elsewhere
    // (alarmSoundFile, future keys) survive; then sync ours.
    QVariantMap settingsRecord = m_settingsExtra;
    settingsRecord[QStringLiteral("lastTimerSeconds")] = m_lastTimerSeconds;
    settingsRecord[QStringLiteral("timerSound")] = m_timerSound;
    settingsRecord[QStringLiteral("timerRecents")] = m_timerRecents;
    settingsRecord[QStringLiteral("stopwatch")] = m_stopwatch;
    settingsRecord[QStringLiteral("timer")] = m_timer;
    settingsRecord[QStringLiteral("alarmSound")] = m_alarmSound;
    settingsRecord[QStringLiteral("alarmVolume")] = m_alarmVolume;
    settingsRecord[QStringLiteral("wakeFromSuspend")] = m_wakeFromSuspend;
    settingsRecord[QStringLiteral("sleepEnabled")] = m_sleepEnabled;
    settingsRecord[QStringLiteral("sleepBedtime")] = m_bedtime;
    settingsRecord[QStringLiteral("sleepWakeTime")] = m_wakeTime;
    settingsRecord[QStringLiteral("sleepDays")] = m_sleepDays;
    settingsRecord[QStringLiteral("sleepReminder")] = m_sleepReminder;
    settingsRecord[QStringLiteral("sleepFocus")] = m_sleepFocus;
    {
        GlassAlarm::SleepSchedule sleep;
        sleep.perDay = m_sleepPerDay;
        settingsRecord[QStringLiteral("sleepPerDay")] =
            GlassAlarm::sleepPerDayToJson(sleep).toVariantMap();
    }
    m_settingsExtra = settingsRecord;
    const QVariantList settings{settingsRecord};
    const bool ok = saveList(QStringLiteral("alarms.json"), m_alarms)
                 && saveList(QStringLiteral("zones.json"), z)
                 && saveList(QStringLiteral("settings.json"), settings);
    // Backend batch1158 (clock1158): name the size refusal
    // honestly instead of a generic write failure.
    const bool oversize = !storeFits(m_alarms) || !storeFits(z)
        || !storeFits(settings);
    m_error = ok ? QString()
        : oversize ? QStringLiteral(
              "That change is too large to save (the clock store "
              "is limited to 4 MB), so the previous clock data "
              "was left unchanged. Shorten it and try again.")
                 : QStringLiteral("Could not write clock data in the app data folder.");
    publishMenuBar();
    emit changed();
}

// Menu-bar presence (app side): publish the stopwatch/timer
// snapshot to the shared glass-ui.conf store the shell watches
// (clock/menuBar*, see menubarstate.h). The daemon republishes
// from settings.json while Clock is closed; publish() itself
// suppresses no-change writes, so calling it on every persist
// never churns the store.
void ClockBackend::publishMenuBar() {
    MenuBarState::publish(MenuBarState::snapshot(
        m_stopwatch, m_timer, QDateTime::currentMSecsSinceEpoch()));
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
QVariantMap ClockBackend::localZoneDetails() const {
    return WorldClock::row(localZoneName(),
                           QDateTime::currentDateTimeUtc(),
                           QDateTime::currentDateTime(), true);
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
            out << WorldClock::row(id, utcNow, localNow, true);
    return out;
}
QVariantMap ClockBackend::meetingTimes(const QString& date,
                                       const QString& time,
                                       const QString& sourceZoneId) const {
    auto refuse = [](const QString& error) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), error},
                           {QStringLiteral("note"), QString()},
                           {QStringLiteral("rows"), QVariantList()}};
    };
    // Strict shapes only: QDate/QTime parsing alone would accept
    // "2026-2-3" or "7:5", which then converts a time other
    // than the one on screen.
    const QDate d = QDate::fromString(date, QStringLiteral("yyyy-MM-dd"));
    if (!d.isValid()
            || d.toString(QStringLiteral("yyyy-MM-dd")) != date)
        return refuse(QStringLiteral(
            "Enter the date as YYYY-MM-DD."));
    const QTime t = QTime::fromString(time, QStringLiteral("HH:mm"));
    if (!t.isValid() || t.toString(QStringLiteral("HH:mm")) != time)
        return refuse(QStringLiteral(
            "Enter the time as HH:mm (24-hour)."));
    const QString local = localZoneName();
    if (sourceZoneId != local && !m_zones.contains(sourceZoneId))
        return refuse(QStringLiteral(
            "Pick your city or a saved city as the meeting-time "
            "source."));
    QStringList ids{local};
    ids += m_zones; // meetingTimes dedupes (local may be saved)
    return WorldClock::meetingTimes(ids, sourceZoneId, d, t);
}
QVariantList ClockBackend::searchZones(const QString& query) const {
    // Batch743: fold the query and every candidate through
    // WorldClock::searchKey -- the tz ids are ASCII-ised, so a
    // plain toLower() contains() never matched the spelling a
    // person types ("São Paulo", "Zürich", "N'Djamena",
    // "New-York") and the city simply did not exist in search.
    const QString q = WorldClock::searchKey(query);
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
        WorldClock::splitZone(id, city, region);
        const QString cityL = WorldClock::searchKey(city);
        const QString idL = WorldClock::searchKey(id);
        const QString regionL = WorldClock::searchKey(region);
        int rank = -1;
        if (cityL.startsWith(q)) rank = 0;
        else if (cityL.contains(q)) rank = 1;
        else if (idL.contains(q) || regionL.contains(q)) rank = 2;
        if (rank >= 0) hits << Hit{rank, id};
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        return a.rank != b.rank ? a.rank < b.rank : a.id < b.id;
    });
    QVariantList out;
    for (const Hit& h : hits) {
        if (out.size() >= 24) break;
        out << WorldClock::row(h.id, utcNow, localNow, m_zones.contains(h.id));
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
namespace {
GlassAlarm::SleepSchedule sleepOf(
        bool enabled, const QString& bedtime, const QString& wakeTime,
        const QString& days,
        const QMap<int, GlassAlarm::SleepDayOverride>& perDay = {}) {
    GlassAlarm::SleepSchedule s;
    s.enabled = enabled;
    s.bedtime = QTime::fromString(bedtime.trimmed(), QStringLiteral("HH:mm"));
    s.wakeTime = QTime::fromString(wakeTime.trimmed(), QStringLiteral("HH:mm"));
    s.days = days;
    s.perDay = perDay;
    return s;
}
QString sleepDayLabel(const QDateTime& when, const QDate& today,
                      bool bedtime) {
    const int diff = int(today.daysTo(when.date()));
    if (bedtime && when.time().hour() >= 12) {
        if (diff == 0) return QStringLiteral("tonight");
        if (diff == 1) return QStringLiteral("tomorrow night");
    }
    if (diff == 0) return QStringLiteral("today");
    if (diff == 1) return QStringLiteral("tomorrow");
    return when.toString(QStringLiteral("ddd"));
}
} // namespace

QString ClockBackend::sleepSummary() const {
    const GlassAlarm::SleepSchedule s = sleepOf(
        m_sleepEnabled, m_bedtime, m_wakeTime, m_sleepDays, m_sleepPerDay);
    const QString duration = GlassAlarm::sleepDurationLabel(
        GlassAlarm::sleepDurationMinutes(s.bedtime, s.wakeTime));
    const QString perDay = m_sleepPerDay.isEmpty()
        ? QString() : QStringLiteral(" · Per-day times");
    if (!m_sleepEnabled)
        return duration + QStringLiteral(" in bed · Wake alarm off")
             + perDay;
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime bed = GlassAlarm::nextSleepBedtime(s, now);
    const QDateTime wake = GlassAlarm::nextSleepWake(s, now);
    QString out = duration + QStringLiteral(" in bed");
    if (GlassAlarm::inSleepWindow(s, now))
        out += QStringLiteral(" · In sleep window now");
    else if (bed.isValid())
        out += QStringLiteral(" · Bedtime ")
             + bed.toString(QStringLiteral("HH:mm")) + QLatin1Char(' ')
             + sleepDayLabel(bed, now.date(), true);
    if (wake.isValid())
        out += QStringLiteral(" · Wake Up ")
             + wake.toString(QStringLiteral("HH:mm")) + QLatin1Char(' ')
             + sleepDayLabel(wake, now.date(), false);
    return out + perDay;
}

void ClockBackend::syncSleepAlarm() {
    // Desired managed records: one per distinct effective wake time.
    const GlassAlarm::SleepSchedule schedule = sleepOf(
        m_sleepEnabled, m_bedtime, m_wakeTime, m_sleepDays, m_sleepPerDay);
    const QList<GlassAlarm::SleepWakeAlarm> desired =
        GlassAlarm::sleepWakeAlarms(schedule);
    QSet<QString> desiredIds;
    for (const auto& g : desired) desiredIds << g.id;
    // Drop managed rows whose group no longer exists (a per-day time
    // was cleared/merged); user alarms are never touched.
    for (int i = m_alarms.size() - 1; i >= 0; --i) {
        const QString id = m_alarms[i].toMap()
                               .value(QStringLiteral("id")).toString();
        if (GlassAlarm::isSleepWakeAlarmId(id) && !desiredIds.contains(id))
            m_alarms.removeAt(i);
    }
    for (const auto& g : desired) {
        const QString time = g.time.toString(QStringLiteral("HH:mm"));
        bool found = false;
        for (QVariant& v : m_alarms) {
            QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("id")).toString() != g.id) continue;
            found = true;
            const bool changed =
                m.value(QStringLiteral("time")).toString() != time
                || m.value(QStringLiteral("days")).toString() != g.days
                || m.value(QStringLiteral("enabled")).toBool()
                       != m_sleepEnabled;
            m[QStringLiteral("time")] = time;
            m[QStringLiteral("label")] = QStringLiteral("Wake Up");
            m[QStringLiteral("days")] = g.days;
            m[QStringLiteral("enabled")] = m_sleepEnabled;
            m[QStringLiteral("kind")] = QStringLiteral("sleep-wake");
            // Re-arm only on a real change so a no-op save cannot make
            // a past-today wake time look freshly armed to the daemon.
            if (changed && m_sleepEnabled)
                m[QStringLiteral("armedAt")] = nowIso();
            v = m;
            break;
        }
        if (!found && m_sleepEnabled) // never create a disabled row
            m_alarms << QVariantMap{
                {QStringLiteral("id"), g.id},
                {QStringLiteral("time"), time},
                {QStringLiteral("label"), QStringLiteral("Wake Up")},
                {QStringLiteral("enabled"), true},
                {QStringLiteral("days"), g.days},
                {QStringLiteral("kind"), QStringLiteral("sleep-wake")},
                {QStringLiteral("armedAt"), nowIso()}};
    }
}

void ClockBackend::reconcileSleepAlarm() {
    bool anyRow = false, anyEnabled = false;
    for (const QVariant& v : m_alarms) {
        const QVariantMap m = v.toMap();
        if (!GlassAlarm::isSleepWakeAlarmId(
                m.value(QStringLiteral("id")).toString()))
            continue;
        anyRow = true;
        anyEnabled = anyEnabled
            || m.value(QStringLiteral("enabled")).toBool();
    }
    if (!anyRow) {
        if (m_sleepEnabled) { // rows deleted while closed; re-arm
            syncSleepAlarm();
            persist();
        }
        return;
    }
    // The records are what glass-alarmd rings: if every Wake Up row
    // was switched off behind the app's back, the schedule is off.
    // Times/days come from settings (per-day groups have no single
    // row to adopt from), so sync rewrites any drifted row.
    bool dirty = false;
    if (anyEnabled != m_sleepEnabled) {
        m_sleepEnabled = anyEnabled;
        dirty = true;
    }
    const QVariantList before = m_alarms;
    syncSleepAlarm();
    if (dirty || m_alarms != before) persist();
}

void ClockBackend::saveSleepSchedule(bool enabled, const QString& bedtime,
                                     const QString& wakeTime,
                                     const QString& daysCsv) {
    QString days;
    QString error;
    if (!GlassAlarm::normalizeSleepDays(daysCsv, &days, &error)) {
        m_error = error;
        emit changed();
        return;
    }
    const GlassAlarm::SleepSchedule s =
        sleepOf(enabled, bedtime, wakeTime, days, m_sleepPerDay);
    if (!GlassAlarm::validSleepSchedule(s, &error)) {
        m_error = error;
        emit changed();
        return;
    }
    const QString bed = s.bedtime.toString(QStringLiteral("HH:mm"));
    const QString wake = s.wakeTime.toString(QStringLiteral("HH:mm"));
    if (enabled == m_sleepEnabled && bed == m_bedtime
        && wake == m_wakeTime && days == m_sleepDays) {
        if (!m_error.isEmpty()) { m_error.clear(); emit changed(); }
        return; // focus-loss saves land here; no rewrite, no re-arm
    }
    m_sleepEnabled = enabled;
    m_bedtime = bed;
    m_wakeTime = wake;
    m_sleepDays = days;
    m_error.clear();
    syncSleepAlarm();
    persist();
}
QVariantList ClockBackend::sleepPerDay() const {
    const GlassAlarm::SleepSchedule s = sleepOf(
        m_sleepEnabled, m_bedtime, m_wakeTime, m_sleepDays, m_sleepPerDay);
    QVariantList out;
    for (int day = 1; day <= 7; ++day) {
        const GlassAlarm::SleepDayTimes t =
            GlassAlarm::sleepDayTimes(s, day);
        const auto it = m_sleepPerDay.constFind(day);
        const QString mode = it == m_sleepPerDay.constEnd()
            ? QStringLiteral("default")
            : it->off ? QStringLiteral("off")
                      : QStringLiteral("custom");
        out << QVariantMap{
            {QStringLiteral("day"), day},
            {QStringLiteral("mode"), mode},
            {QStringLiteral("on"), t.on},
            // Effective pair; for default/off this is the base pair,
            // which seeds the custom editor fields.
            {QStringLiteral("bedtime"),
             (t.custom && t.on ? t.bedtime : s.bedtime)
                 .toString(QStringLiteral("HH:mm"))},
            {QStringLiteral("wakeTime"),
             (t.custom && t.on ? t.wakeTime : s.wakeTime)
                 .toString(QStringLiteral("HH:mm"))}};
    }
    return out;
}

void ClockBackend::saveSleepDay(int day, const QString& mode,
                                const QString& bedtime,
                                const QString& wakeTime) {
    if (day < 1 || day > 7) {
        m_error = QStringLiteral(
            "Sleep schedule days must be weekdays (Mon–Sun).");
        emit changed();
        return;
    }
    QMap<int, GlassAlarm::SleepDayOverride> perDay = m_sleepPerDay;
    if (mode == QStringLiteral("default")) {
        perDay.remove(day);
    } else if (mode == QStringLiteral("off")) {
        GlassAlarm::SleepDayOverride o;
        o.off = true;
        perDay.insert(day, o);
    } else if (mode == QStringLiteral("custom")) {
        GlassAlarm::SleepDayOverride o;
        o.bedtime = QTime::fromString(bedtime.trimmed(),
                                      QStringLiteral("HH:mm"));
        o.wakeTime = QTime::fromString(wakeTime.trimmed(),
                                       QStringLiteral("HH:mm"));
        perDay.insert(day, o);
    } else {
        m_error = QStringLiteral("Unknown per-day sleep mode.");
        emit changed();
        return;
    }
    if (perDay == m_sleepPerDay) {
        if (!m_error.isEmpty()) { m_error.clear(); emit changed(); }
        return; // no-op save; no rewrite, no re-arm
    }
    QString error;
    const GlassAlarm::SleepSchedule s = sleepOf(
        m_sleepEnabled, m_bedtime, m_wakeTime, m_sleepDays, perDay);
    if (!GlassAlarm::validSleepSchedule(s, &error)) {
        m_error = error;
        emit changed();
        return;
    }
    m_sleepPerDay = perDay;
    m_error.clear();
    syncSleepAlarm();
    persist();
}
void ClockBackend::saveSleepReminder(bool on) {
    if (on == m_sleepReminder) return;
    m_sleepReminder = on;
    persist(); // daemon watches settings.json and re-reads it
}
void ClockBackend::saveSleepFocus(bool on) {
    if (on == m_sleepFocus) return;
    m_sleepFocus = on;
    // Persisting re-reads in the daemon at once, so switching
    // this off mid-window also clears a Sleep Focus it turned
    // on (ownership rule in sleepFocusDecision), and switching
    // it on mid-window turns Sleep Focus on tonight.
    persist();
}

void ClockBackend::addAlarm(const QString& time, const QString& label,
                            const QString& daysCsv) {
    if (!validAlarmTime(time)) return;
    QVariantList candidate = m_alarms;
    candidate << QVariantMap{{QStringLiteral("id"), newId()},
                            {QStringLiteral("time"), time.trimmed()},
                            {QStringLiteral("label"), label.trimmed()},
                            {QStringLiteral("enabled"), true},
                            {QStringLiteral("days"), daysCsv},
                            {QStringLiteral("armedAt"), nowIso()}};
    // Backend batch1158 (clock1158): refuse before mutating
    // memory or disk when the candidate store would pass the
    // loader's 4 MiB bound (saveList is the backstop for every
    // other mutator).
    if (!storeFits(candidate)) {
        m_error = QStringLiteral(
            "That alarm is too large to save (the clock store "
            "is limited to 4 MB). Shorten the label and try again.");
        emit changed();
        return;
    }
    m_alarms = candidate;
    persist();
}
void ClockBackend::editAlarm(const QString& id, const QString& time,
                             const QString& label, const QString& daysCsv) {
    if (GlassAlarm::isSleepWakeAlarmId(id)) {
        if (m_sleepPerDay.isEmpty()) {
            // Editing the Wake Up row edits the schedule's wake side
            // (label stays "Wake Up", Repeat: Never is not a schedule).
            saveSleepSchedule(true, m_bedtime, time, daysCsv);
            return;
        }
        // Per-day schedule: the row is one wake-time group. Editing
        // its time retimes exactly that group's days (custom days
        // keep their bedtime; base days move the base wake). The
        // repeat days themselves live in the Sleep Schedule card.
        const GlassAlarm::SleepSchedule s = sleepOf(
            m_sleepEnabled, m_bedtime, m_wakeTime, m_sleepDays,
            m_sleepPerDay);
        const QTime newWake = QTime::fromString(
            time.trimmed(), QStringLiteral("HH:mm"));
        for (const auto& g : GlassAlarm::sleepWakeAlarms(s)) {
            if (g.id != id) continue;
            QString days;
            if (!GlassAlarm::normalizeSleepDays(daysCsv, &days)
                    || days != g.days) {
                m_error = QStringLiteral(
                    "Per-day wake days are edited in the Sleep "
                    "Schedule card above.");
                emit changed();
                return;
            }
            QMap<int, GlassAlarm::SleepDayOverride> perDay =
                m_sleepPerDay;
            QString wake = m_wakeTime;
            const QList<int> groupDays = g.days.isEmpty()
                ? QList<int>{1, 2, 3, 4, 5, 6, 7}
                : [&] {
                      QList<int> d;
                      for (const QString& t :
                           g.days.split(QLatin1Char(',')))
                          d << t.toInt();
                      return d;
                  }();
            for (int day : groupDays) {
                const auto it = perDay.find(day);
                if (it != perDay.end() && !it->off)
                    it->wakeTime = newWake;
                else
                    wake = time.trimmed();
            }
            QString error;
            if (!GlassAlarm::validSleepSchedule(
                    sleepOf(true, m_bedtime, wake, m_sleepDays, perDay),
                    &error)) {
                m_error = error;
                emit changed();
                return;
            }
            m_sleepEnabled = true;
            m_wakeTime = QTime::fromString(wake, QStringLiteral("HH:mm"))
                             .toString(QStringLiteral("HH:mm"));
            m_sleepPerDay = perDay;
            m_error.clear();
            syncSleepAlarm();
            persist();
            return;
        }
        m_error = QStringLiteral(
            "That Wake Up row no longer matches the Sleep Schedule.");
        emit changed();
        return;
    }
    if (!validAlarmTime(time)) return;
    QVariantList candidate = m_alarms;
    for (QVariant& v : candidate) {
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
    // Backend batch1158 (clock1158): same candidate bound as
    // addAlarm -- an oversize edit must not poison the
    // in-memory list so every later save keeps failing.
    if (!storeFits(candidate)) {
        m_error = QStringLiteral(
            "That alarm is too large to save (the clock store "
            "is limited to 4 MB). Shorten the label and try again.");
        emit changed();
        return;
    }
    m_alarms = candidate;
    persist();
}
void ClockBackend::toggleAlarm(const QString& id) {
    if (GlassAlarm::isSleepWakeAlarmId(id)) {
        // Any Wake Up group row toggles the whole schedule.
        saveSleepSchedule(!m_sleepEnabled, m_bedtime, m_wakeTime,
                          m_sleepDays);
        return;
    }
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
    if (GlassAlarm::isSleepWakeAlarmId(id)) {
        // Deleting a Wake Up row turns the schedule off and removes
        // every managed group row, so none is left ringing.
        m_sleepEnabled = false;
        for (int i = m_alarms.size() - 1; i >= 0; --i)
            if (GlassAlarm::isSleepWakeAlarmId(
                    m_alarms[i].toMap()
                        .value(QStringLiteral("id")).toString()))
                m_alarms.removeAt(i);
        persist();
        return;
    }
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
        m_firedKeys.insert(QStringLiteral("snooze@") + stamp);
        playAlarmSound(); // ring, never a silent banner
        return m_snoozeLabel.isEmpty() ? QStringLiteral("Alarm (snoozed)")
                                       : m_snoozeLabel + QStringLiteral(" (snoozed)");
    }
    // Prune fired keys from earlier minutes so the set stays tiny.
    for (auto it = m_firedKeys.begin(); it != m_firedKeys.end();)
        it = it->endsWith(stamp) ? std::next(it) : m_firedKeys.erase(it);
    const QStringList due = GlassAlarm::dueAlarmIds(m_alarms, now, m_firedKeys);
    if (due.isEmpty()) return QString();
    // Fire every alarm due this minute (banner names the first;
    // the rest are in the same ring, not suppressed).
    QString banner;
    bool changed = false;
    for (const QString& id : due) {
        m_firedKeys.insert(id + QLatin1Char('@') + stamp);
        for (QVariant& av : m_alarms) {
            QVariantMap am = av.toMap();
            if (am.value(QStringLiteral("id")).toString() != id) continue;
            m_lastFiredId = id;
            const QString label =
                am.value(QStringLiteral("label")).toString();
            if (banner.isEmpty()) {
                m_snoozeLabel = label;
                banner = (label.isEmpty() ? QStringLiteral("Alarm")
                                          : label)
                    + QStringLiteral(" · ")
                    + am.value(QStringLiteral("time")).toString();
            }
            if (am.value(QStringLiteral("days")).toString()
                    == QStringLiteral("never")) {
                am[QStringLiteral("enabled")] = false; // one-time: off after firing
                av = am;
                changed = true;
            }
            break;
        }
    }
    if (changed) persist();
    playAlarmSound();
    return banner;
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
    // batch586: screenshot QA state is armed only offscreen
    // with GLASS_SCREENSHOT (scripts/screenshots.sh); a leaked
    // session env must never preselect a production UI state.
    if (qEnvironmentVariable("QT_QPA_PLATFORM")
            != QLatin1String("offscreen")
        || qgetenv("GLASS_SCREENSHOT").isEmpty())
        return QString();
    return QString::fromLocal8Bit(qgetenv("GLASS_CLOCK_STATE"));
}
void ClockBackend::saveTimerSeconds(int seconds) {
    if (seconds <= 0 || seconds == m_lastTimerSeconds) return;
    m_lastTimerSeconds = seconds;
    persist();
}
void ClockBackend::recordTimerUse(int seconds, const QString& label) {
    if (seconds <= 0) return;
    m_lastTimerSeconds = seconds;
    m_timerRecents = TimerRecents::record(m_timerRecents, seconds, label);
    persist();
}
void ClockBackend::removeTimerRecent(int seconds, const QString& label) {
    const QVariantList next =
        TimerRecents::remove(m_timerRecents, seconds, label);
    if (next == m_timerRecents) return;
    m_timerRecents = next;
    persist();
}
void ClockBackend::clearTimerRecents() {
    if (m_timerRecents.isEmpty()) return;
    m_timerRecents.clear();
    persist();
}

void ClockBackend::saveStopwatch(bool running, double elapsedMs,
                                 double anchorMs, double lapStartMs,
                                 const QVariantList& laps) {
    QVariantMap next = StopwatchState::make(
        running, elapsedMs, anchorMs, lapStartMs, laps,
        double(QDateTime::currentMSecsSinceEpoch()));
    if (!next.value(QStringLiteral("running")).toBool()
            && next.value(QStringLiteral("elapsedMs")).toDouble() <= 0
            && next.value(QStringLiteral("laps")).toList().isEmpty())
        next.clear();
    if (next == m_stopwatch) return;
    m_stopwatch = next;
    persist();
}
void ClockBackend::saveTimer(bool running, bool finished,
                             int totalSeconds, double remainingMs,
                             double endAtMs, const QString& label) {
    QVariantMap next = TimerState::make(
        running, finished, totalSeconds, remainingMs, endAtMs, label,
        double(QDateTime::currentMSecsSinceEpoch()));
    if (next.value(QStringLiteral("totalSeconds")).toInt() <= 0)
        next.clear();
    if (next == m_timer) return;
    m_timer = next;
    persist();
}
void ClockBackend::saveTimerSound(const QString& sound) {
    if (!GlassAlarm::isKnownTimerSound(sound)) return;
    const QString tone = GlassAlarm::timerSoundTone(sound);
    if (tone == m_timerSound) return;
    m_timerSound = tone;
    persist();
}

void ClockBackend::killTimerProc() {
    if (!m_timerProc) return;
    QProcess* proc = m_timerProc;
    m_timerProc = nullptr;
    proc->disconnect(this);
    proc->kill();
    proc->deleteLater();
}

void ClockBackend::startTimerTone(bool repeat) {
    startTone(repeat, m_timerSound, QString());
}
void ClockBackend::playAlarmSound() {
    startTone(true, m_alarmSound,
              m_settingsExtra.value(QStringLiteral("alarmSoundFile"))
                  .toString());
}
void ClockBackend::stopAlarmSound() { stopTimerSound(); }
void ClockBackend::startTone(bool repeat, const QString& soundName,
                             const QString& soundFile) {
    // A repeat restart keeps the original 60 s deadline; only the
    // first ring (or a preview, which never rings) resets it.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 ringUntil = !repeat ? 0
        : m_timerRingUntilMs > now ? m_timerRingUntilMs
                                   : now + 60 * 1000;
    killTimerProc();
    m_timerRingUntilMs = 0;
    if (soundName == QStringLiteral("none") || m_alarmVolume <= 0)
        return; // the user's own silent choice, not a failure
    GlassAlarm::AlarmSettings settings;
    settings.soundName = soundName;
    settings.soundFile = soundFile;
    settings.volume = m_alarmVolume;
    bool silent = false;
    const QString file = GlassAlarm::resolveAlarmSoundFile(settings, &silent);
    if (silent) return;
    if (file.isEmpty()) {
        m_error = QStringLiteral("Timer sound file not found — bundled tones are not installed yet.");
        emit changed();
        return;
    }
    const GlassAlarm::SoundPlayerCommand cmd =
        GlassAlarm::soundPlayerCommand(file, m_alarmVolume);
    if (cmd.program.isEmpty()) {
        m_error = QStringLiteral("No sound player found (paplay/pw-play/ffplay/aplay) — timer finished silently.");
        emit changed();
        return;
    }
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit changed();
    }
    m_timerRingUntilMs = ringUntil;
    m_timerProc = new QProcess(this);
    m_timerProc->setProcessEnvironment(
        GlassAlarm::scrubbedClockEnvironment());
    QProcess* proc = m_timerProc;
    // A player that vanishes between resolve and start emits
    // FailedToStart and no finished(): clear the proc and the ring
    // deadline and say so, never leak it and pretend to ring.
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc](QProcess::ProcessError e) {
                if (e != QProcess::FailedToStart || m_timerProc != proc)
                    return;
                m_timerProc = nullptr;
                m_timerRingUntilMs = 0;
                proc->deleteLater();
                m_error = QStringLiteral(
                    "Sound player could not start "
                    "(paplay/pw-play/ffplay/aplay).");
                emit changed();
            });
    connect(proc, &QProcess::finished, this,
            [this, proc, soundName, soundFile](int code, QProcess::ExitStatus status) {
                if (m_timerProc != proc) return;
                m_timerProc = nullptr;
                proc->deleteLater();
                if (status != QProcess::NormalExit || code != 0) {
                    // Started but failed (no audio server, dead
                    // sink, crash): say so and stop. Repeating
                    // would respawn the failing player in a tight
                    // loop until the 60 s cap, silently (the
                    // alarm daemon already stops + logs here).
                    // Dismiss/stop kills via killTimerProc, which
                    // disconnects first, so this is a real failure.
                    m_timerRingUntilMs = 0;
                    m_error = status != QProcess::NormalExit
                        ? QStringLiteral(
                              "Sound player crashed "
                              "(paplay/pw-play/ffplay/aplay) — "
                              "no sound played.")
                        : QStringLiteral(
                              "Sound player exited with code %1 "
                              "(paplay/pw-play/ffplay/aplay) — "
                              "no sound played.").arg(code);
                    emit changed();
                    return;
                }
                // Ring again until dismissed or the 60 s cap passes.
                if (m_timerRingUntilMs > QDateTime::currentMSecsSinceEpoch())
                    startTone(true, soundName, soundFile);
                else
                    m_timerRingUntilMs = 0;
            });
    m_timerProc->start(cmd.program, cmd.args);
}

void ClockBackend::playTimerSound() { startTimerTone(true); }
void ClockBackend::previewTimerSound() { startTimerTone(false); }
void ClockBackend::stopTimerSound() {
    m_timerRingUntilMs = 0;
    killTimerProc();
}

void ClockBackend::saveAlarmSound(const QString& name) {
    if (name != QStringLiteral("none")
        && !GlassAlarm::bundledAlarmSounds().contains(name))
        return;
    if (name == m_alarmSound) return;
    m_alarmSound = name;
    persist();
}
void ClockBackend::saveAlarmVolume(int volume) {
    volume = qBound(0, volume, 100);
    if (volume == m_alarmVolume) return;
    m_alarmVolume = volume;
    persist();
}
void ClockBackend::saveWakeFromSuspend(bool on) {
    if (on == m_wakeFromSuspend) return;
    m_wakeFromSuspend = on;
    persist(); // daemon watches settings.json and (un)programs the wake
}
void ClockBackend::previewAlarmSound() {
    if (m_previewProc) {
        m_previewProc->kill();
        m_previewProc->deleteLater();
        m_previewProc = nullptr;
    }
    GlassAlarm::AlarmSettings settings;
    settings.soundName = m_alarmSound;
    settings.volume = m_alarmVolume;
    settings.soundFile = m_settingsExtra
        .value(QStringLiteral("alarmSoundFile")).toString();
    bool silent = false;
    const QString file = GlassAlarm::resolveAlarmSoundFile(settings, &silent);
    if (silent || m_alarmVolume <= 0) {
        m_error = QStringLiteral("Alarm sound is set to none / volume 0 — nothing to preview.");
        emit changed();
        return;
    }
    if (file.isEmpty()) {
        m_error = QStringLiteral("Alarm sound file not found — bundled tones are not installed yet.");
        emit changed();
        return;
    }
    const GlassAlarm::SoundPlayerCommand cmd =
        GlassAlarm::soundPlayerCommand(file, m_alarmVolume);
    if (cmd.program.isEmpty()) {
        m_error = QStringLiteral("No sound player found (paplay/pw-play/ffplay/aplay).");
        emit changed();
        return;
    }
    m_error.clear();
    m_previewProc = new QProcess(this);
    m_previewProc->setProcessEnvironment(
        GlassAlarm::scrubbedClockEnvironment());
    QProcess* proc = m_previewProc;
    // Same FailedToStart race as the timer tone: no finished()
    // follows, so clear the proc and report it instead of leaking
    // the QProcess behind a cleared error.
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc](QProcess::ProcessError e) {
                if (e != QProcess::FailedToStart || m_previewProc != proc)
                    return;
                m_previewProc = nullptr;
                proc->deleteLater();
                m_error = QStringLiteral(
                    "Sound player could not start "
                    "(paplay/pw-play/ffplay/aplay).");
                emit changed();
            });
    connect(proc, &QProcess::finished, this,
            [this, proc](int code, QProcess::ExitStatus status) {
                const bool current = m_previewProc == proc;
                if (current) m_previewProc = nullptr;
                proc->deleteLater();
                // A superseded preview was killed on purpose by
                // the next previewAlarmSound(); only the current
                // player's failure is the user's silent preview.
                if (!current || (status == QProcess::NormalExit
                                 && code == 0))
                    return;
                m_error = status != QProcess::NormalExit
                    ? QStringLiteral(
                          "Sound player crashed "
                          "(paplay/pw-play/ffplay/aplay) — "
                          "no sound played.")
                    : QStringLiteral(
                          "Sound player exited with code %1 "
                          "(paplay/pw-play/ffplay/aplay) — "
                          "no sound played.").arg(code);
                emit changed();
            });
    m_previewProc->start(cmd.program, cmd.args);
    emit changed();
}

void ClockBackend::refreshDaemonState() {
    // Missed list + RTC wake state, written by glass-alarmd.
    QVariantList missed;
    QString wake;
    QFile f(GlassAlarm::statePath());
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            const QJsonObject state = doc.object();
            for (const QJsonValue& v :
                 state.value(QStringLiteral("missed")).toArray()) {
                const QJsonObject m = v.toObject();
                const QDateTime at = QDateTime::fromString(
                    m.value(QStringLiteral("at")).toString(), Qt::ISODate);
                missed << QVariantMap{
                    {QStringLiteral("label"),
                     m.value(QStringLiteral("label")).toString()},
                    {QStringLiteral("at"),
                     at.isValid() ? at.toString(QStringLiteral("HH:mm · ddd d MMM"))
                                  : m.value(QStringLiteral("at")).toString()}};
            }
            const QJsonObject rtc = state.value(QStringLiteral("rtc")).toObject();
            if (!m_wakeFromSuspend) {
                wake = QStringLiteral("Wake from suspend is off — alarms ring on resume.");
            } else if (rtc.value(QStringLiteral("programmed")).toBool()) {
                const QDateTime forAt = QDateTime::fromString(
                    rtc.value(QStringLiteral("for")).toString(), Qt::ISODate);
                wake = QStringLiteral("Wake from suspend programmed")
                     + (forAt.isValid()
                            ? QStringLiteral(" for ")
                                  + forAt.toString(QStringLiteral("HH:mm · ddd"))
                            : QString())
                     + QStringLiteral(".");
            } else if (!rtc.value(QStringLiteral("error")).toString().isEmpty()
                       && !nextAlarm().isEmpty()) {
                wake = QStringLiteral("Wake from suspend is not permitted on this system yet — alarms ring on resume.");
            }
        }
    }
    if (missed != m_missedAlarms || wake != m_wakeStatus) {
        m_missedAlarms = missed;
        m_wakeStatus = wake;
        emit changed();
    }
}

void ClockBackend::clearMissedAlarms() {
    // Tombstone the occurrence keys so the daemon never re-records
    // them; it merges missedDismissed on its next state save.
    QFile f(GlassAlarm::statePath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isObject()) return;
    QJsonObject state = doc.object();
    QJsonArray dismissed = state.value(QStringLiteral("missedDismissed")).toArray();
    for (const QJsonValue& v : state.value(QStringLiteral("missed")).toArray()) {
        const QString key = v.toObject().value(QStringLiteral("key")).toString();
        if (!key.isEmpty() && !dismissed.contains(key)) dismissed << key;
    }
    state[QStringLiteral("missed")] = QJsonArray{};
    state[QStringLiteral("missedDismissed")] = dismissed;
    QSaveFile out(GlassAlarm::statePath());
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(state).toJson());
        out.commit();
    }
    refreshDaemonState();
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
    refreshDaemonState();
}
