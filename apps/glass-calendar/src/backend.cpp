#include "backend.h"
#include "glasswallpaper.h"
#include "icalendar.h"
#include <QDate>
#include <QDateTime>
#include <QRegularExpression>
#include <QSettings>
#include <QSet>
#include <QTime>
#include <QTimeZone>
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#ifdef GLASS_HAVE_QTKEYCHAIN
#include <qt6keychain/keychain.h>
#endif
#ifdef GLASS_HAVE_QTDBUS
#include <QDBusConnection>
#include <QDBusMessage>
#endif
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
    // A short write (full disk / size limit) must never commit the
    // truncated temp over the previous store or claim success:
    // size- and flush-check, cancel on shortfall (batch120).
    // Security batch1035: events.json is private (titles,
    // locations, notes, attendees). Bare QSaveFile landed
    // default-umask 0644, readable by other local accounts
    // wherever home is traversable; Passwords/Notes/Messages
    // batch1025/Contacts batch1030 already save 0600. Drop a
    // planted symlink first and set owner-only permissions on
    // the open temp file so the renamed store is 0600 from
    // birth (a pre-existing loose store tightens on save).
    const QString path = dataFile(name);
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// Security batch940: Settings Privacy > Calendars master switch.
// Calendars has no portal table, so Settings enforces OFF against
// nothing (saved choice only); native Calendar never read the
// switch, so opening it still loaded events.json + caldav.json,
// search/range exposed every event, add/update/remove/import/
// export and CalDAV sync still ran, and glass-calendard (fresh
// CalendarBackend + eventsInRange) still fired alert
// notifications naming event title/location. Mirror Settings'
// privacyMasterOn() exactly: shared store first, legacy
// Settings-local copy second, default on.
bool calendarsMasterOn() {
    const QString key = QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-calendars");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings st(QStringLiteral("GlassOS"),
                 QStringLiteral("glass-settings"));
    return st.value(QStringLiteral("glass-settings-team1/")
                        + key.mid(10),
                    true)
        .toBool();
}
const QString kCalendarsOffNote = QStringLiteral(
    "Calendars is off in Settings, so Calendar can't read your "
    "events. Turn it on in Settings, under Privacy, then try "
    "again. Nothing was read or changed.");
// Grid-helper date input is an ISO calendar date ("2026-12-24", at
// most a signed/extended year): anything longer is not a date the
// views can mean, and parsing/echoing it whole on the GUI thread
// only burns time. Refuse it as invalid instead.
QDate parseGridDate(const QString& date) {
    if (date.size() > 32) return QDate();
    return QDate::fromString(date, Qt::ISODate);
}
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
    if (!m.contains(QStringLiteral("notes"))) m[QStringLiteral("notes")] = QString();
    if (!m.contains(QStringLiteral("rrule"))) m[QStringLiteral("rrule")] = QString();
    if (!m.contains(QStringLiteral("exdates")))
        m[QStringLiteral("exdates")] = QStringList();
    if (!m.contains(QStringLiteral("recurrenceId")))
        m[QStringLiteral("recurrenceId")] = QString();
    if (!m.contains(QStringLiteral("originalDate")))
        m[QStringLiteral("originalDate")] = QString();
    // CalDAV fields (see backend.h); defaults keep old files valid.
    for (const char* key : {"uid", "href", "etag", "calendarHref",
                            "calendarName", "organizer", "organizerName",
                            "selfPartstat", "status", "tzid", "endDate",
                            "conflictKind", "conflictEtag"})
        if (!m.contains(QLatin1String(key))) m[QLatin1String(key)] = QString();
    if (!m.contains(QStringLiteral("kind")))
        m[QStringLiteral("kind")] = QStringLiteral("event");
    if (!m.contains(QStringLiteral("attendees")))
        m[QStringLiteral("attendees")] = QVariantList();
    for (const char* key : {"extraProps", "rawSubcomponents", "rawTimezones"})
        if (!m.contains(QLatin1String(key)))
            m[QLatin1String(key)] = QStringList();
    for (const char* key : {"dirty", "conflict", "forcePush"})
        if (!m.contains(QLatin1String(key))) m[QLatin1String(key)] = false;
    // Alert offset (minutes before start, -1 = none). Older files
    // have no field; out-of-range values are dropped to "none"
    // rather than firing at a nonsense time.
    const int alert = m.value(QStringLiteral("alertMinutes"), -1).toInt();
    m[QStringLiteral("alertMinutes")] =
        (alert >= -1 && alert <= 40320) ? alert : -1;
    for (const char* key : {"sequence", "percentComplete", "priority"})
        if (!m.contains(QLatin1String(key))) m[QLatin1String(key)] = 0;
    m[QStringLiteral("allDay")] = time.isEmpty();
    return m;
}
// Local edits to a synced event must reach the server on next sync.
void markDirty(QVariantMap& m) {
    if (!m.value(QStringLiteral("calendarHref")).toString().isEmpty())
        m[QStringLiteral("dirty")] = true;
}
// A resource is dirty when its master OR any override is: editing a
// single occurrence marks only the override, and the push must
// still send the whole resource.
bool groupDirty(const QVariantList& events, const QVariantMap& master) {
    if (master.value(QStringLiteral("dirty")).toBool()) return true;
    const QString id = master.value(QStringLiteral("id")).toString();
    for (const QVariant& v : events) {
        const QVariantMap o = v.toMap();
        if (o.value(QStringLiteral("recurrenceId")).toString() == id
            && o.value(QStringLiteral("dirty")).toBool())
            return true;
    }
    return false;
}
// Content fingerprint of a resource (master + overrides), excluding
// sync bookkeeping. Compared across a PUT so an edit made while the
// request was in flight stays dirty instead of being silently
// marked synced.
QString resourceFingerprint(const QVariantList& events,
                            const QString& masterId) {
    static const QStringList volatileKeys{
        QStringLiteral("dirty"), QStringLiteral("conflict"),
        QStringLiteral("conflictKind"), QStringLiteral("conflictEtag"),
        QStringLiteral("forcePush"), QStringLiteral("etag"),
        QStringLiteral("href"), QStringLiteral("created"),
        QStringLiteral("updated"), QStringLiteral("sequence")};
    QStringList parts;
    for (const QVariant& v : events) {
        QVariantMap m = v.toMap();
        const bool isMaster =
            m.value(QStringLiteral("id")).toString() == masterId;
        const bool isOverride =
            m.value(QStringLiteral("recurrenceId")).toString() == masterId;
        if (!isMaster && !isOverride) continue;
        for (const QString& k : volatileKeys) m.remove(k);
        parts << (isMaster ? QStringLiteral("M:") : QStringLiteral("O:"))
            + QString::fromUtf8(QJsonDocument(
                  QJsonObject::fromVariantMap(m)).toJson(
                  QJsonDocument::Compact));
    }
    std::sort(parts.begin(), parts.end());
    return parts.join(QLatin1Char('\n'));
}
// Multi-day span: endDate is the LAST day (inclusive), "" (or a
// value on/before the start, e.g. odd server data) = single day.
// Returns the number of extra days beyond the start date.
int spanExtraDays(const QVariantMap& m) {
    const QDate start = QDate::fromString(
        m.value(QStringLiteral("date")).toString(), Qt::ISODate);
    const QDate end = QDate::fromString(
        m.value(QStringLiteral("endDate")).toString(), Qt::ISODate);
    if (!start.isValid() || !end.isValid() || end <= start) return 0;
    return int(start.daysTo(end));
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


// ---- Recurrence (RRULE) engine ------------------------------------
// RFC 5545 subset: FREQ=DAILY|WEEKLY|MONTHLY|YEARLY, INTERVAL,
// COUNT, UNTIL, BYDAY (ordinal for MONTHLY/YEARLY), BYMONTHDAY,
// BYMONTH, BYSETPOS, WKST. Anything else is a named error.
namespace {
struct RRule {
    QString freq;                 // DAILY|WEEKLY|MONTHLY|YEARLY
    int interval = 1;
    int count = -1;               // -1 = unbounded by count
    QDate until;                  // invalid = unbounded by date
    QTime untilTime;              // valid only with datetime UNTIL
    QList<QPair<int, int>> byDay; // (weekday 1=Mon..7=Sun, ordinal 0=plain)
    QList<int> byMonthDay;        // 1..31 / -31..-1
    QList<int> byMonth;           // 1..12
    QList<int> bySetPos;          // 1..366 / negative
    int wkst = 1;                 // Monday
};
int weekdayCode(const QString& code) {
    static const QStringList codes = {QStringLiteral("MO"), QStringLiteral("TU"),
        QStringLiteral("WE"), QStringLiteral("TH"), QStringLiteral("FR"),
        QStringLiteral("SA"), QStringLiteral("SU")};
    const int i = codes.indexOf(code);
    return i < 0 ? 0 : i + 1;
}
QString weekdayName(int weekday) {
    static const QStringList names = {QStringLiteral("Mon"), QStringLiteral("Tue"),
        QStringLiteral("Wed"), QStringLiteral("Thu"), QStringLiteral("Fri"),
        QStringLiteral("Sat"), QStringLiteral("Sun")};
    return (weekday >= 1 && weekday <= 7) ? names[weekday - 1] : QString();
}
bool parseRRule(const QString& raw, RRule& rule, QString& error) {
    rule = RRule();
    QString text = raw.trimmed();
    if (text.startsWith(QStringLiteral("RRULE:"), Qt::CaseInsensitive))
        text = text.mid(6);
    if (text.isEmpty()) { error = QStringLiteral("empty recurrence rule"); return false; }
    QSet<QString> seen;
    for (const QString& part : text.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const int eq = part.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            error = QStringLiteral("recurrence part '%1' is not KEY=value").arg(part);
            return false;
        }
        const QString key = part.left(eq).trimmed().toUpper();
        const QString value = part.mid(eq + 1).trimmed().toUpper();
        if (seen.contains(key)) {
            error = QStringLiteral("recurrence part %1 given twice").arg(key);
            return false;
        }
        seen.insert(key);
        auto intList = [&value](QList<int>& out, int lo, int hi) {
            for (const QString& tok : value.split(QLatin1Char(','))) {
                bool ok = false;
                const int v = tok.trimmed().toInt(&ok);
                if (!ok || v < lo || v > hi || v == 0) return false;
                if (!out.contains(v)) out.append(v);
            }
            return !out.isEmpty();
        };
        if (key == QStringLiteral("FREQ")) {
            if (!QStringList{QStringLiteral("DAILY"), QStringLiteral("WEEKLY"),
                             QStringLiteral("MONTHLY"), QStringLiteral("YEARLY")}
                     .contains(value)) {
                error = QStringLiteral("unsupported recurrence frequency '%1' "
                                       "(daily, weekly, monthly or yearly)").arg(value);
                return false;
            }
            rule.freq = value;
        } else if (key == QStringLiteral("INTERVAL")) {
            bool ok = false;
            rule.interval = value.toInt(&ok);
            if (!ok || rule.interval < 1 || rule.interval > 366) {
                error = QStringLiteral("recurrence interval must be 1–366");
                return false;
            }
        } else if (key == QStringLiteral("COUNT")) {
            bool ok = false;
            rule.count = value.toInt(&ok);
            if (!ok || rule.count < 1 || rule.count > 5000) {
                error = QStringLiteral("recurrence count must be 1–5000");
                return false;
            }
        } else if (key == QStringLiteral("UNTIL")) {
            // YYYYMMDD or YYYYMMDDTHHMMSS[Z] (dashed date / colon
            // time spellings stay accepted, as before). A Z UNTIL
            // (required by RFC 5545 when DTSTART is zone-aware) is
            // an instant and converts to local wall time for
            // expansion; a bare datetime is local wall time as
            // written. Backend batch1008: the whole value must
            // match that grammar -- a malformed time (T250000,
            // T0900) used to be silently dropped, widening the
            // series to the whole UNTIL date, and trailing junk
            // was accepted outright. Refuse it by name instead,
            // like every other bad recurrence part.
            static const QRegularExpression untilRe(QStringLiteral(
                "^(\\d{4})-?(\\d{2})-?(\\d{2})"
                "(?:T(\\d{2}):?(\\d{2}):?(\\d{2})(Z)?)?$"));
            const auto um = untilRe.match(value);
            if (!um.hasMatch()) {
                error = QStringLiteral("recurrence end date '%1' is not a date").arg(value);
                return false;
            }
            rule.until = QDate(um.captured(1).toInt(),
                               um.captured(2).toInt(),
                               um.captured(3).toInt());
            if (!rule.until.isValid()) {
                error = QStringLiteral("recurrence end date '%1' is not a date").arg(value);
                return false;
            }
            if (!um.captured(4).isEmpty()) {
                rule.untilTime = QTime(um.captured(4).toInt(),
                                       um.captured(5).toInt(),
                                       um.captured(6).toInt());
                if (!rule.untilTime.isValid()) {
                    error = QStringLiteral(
                        "recurrence end time '%1' is not a time")
                        .arg(value);
                    return false;
                }
                if (!um.captured(7).isEmpty()) {
                    const QDateTime local = QDateTime(rule.until,
                        rule.untilTime, Qt::UTC).toLocalTime();
                    rule.until = local.date();
                    rule.untilTime = local.time();
                }
            }
        } else if (key == QStringLiteral("BYDAY")) {
            static const QRegularExpression re(
                QStringLiteral("^([+-]?\\d{1,2})?(MO|TU|WE|TH|FR|SA|SU)$"));
            for (const QString& tok : value.split(QLatin1Char(','))) {
                const auto m = re.match(tok.trimmed());
                if (!m.hasMatch()) {
                    error = QStringLiteral("bad recurrence weekday '%1'").arg(tok);
                    return false;
                }
                const int ordinal = m.captured(1).isEmpty()
                    ? 0 : m.captured(1).toInt();
                if (ordinal < -53 || ordinal > 53 || ordinal == 0
                    && !m.captured(1).isEmpty()) {
                    error = QStringLiteral("bad recurrence weekday ordinal in '%1'").arg(tok);
                    return false;
                }
                const QPair<int, int> entry{weekdayCode(m.captured(2)), ordinal};
                if (!rule.byDay.contains(entry)) rule.byDay.append(entry);
            }
        } else if (key == QStringLiteral("BYMONTHDAY")) {
            if (!intList(rule.byMonthDay, -31, 31)) {
                error = QStringLiteral("recurrence month days must be 1–31 or -31–-1");
                return false;
            }
        } else if (key == QStringLiteral("BYMONTH")) {
            if (!intList(rule.byMonth, 1, 12)) {
                error = QStringLiteral("recurrence months must be 1–12");
                return false;
            }
        } else if (key == QStringLiteral("BYSETPOS")) {
            if (!intList(rule.bySetPos, -366, 366)) {
                error = QStringLiteral("recurrence positions must be 1–366 or negative");
                return false;
            }
        } else if (key == QStringLiteral("WKST")) {
            rule.wkst = weekdayCode(value);
            if (rule.wkst == 0) {
                error = QStringLiteral("bad recurrence week start '%1'").arg(value);
                return false;
            }
        } else {
            error = QStringLiteral("unsupported recurrence part %1 — "
                                   "it would be ignored, so the rule is refused")
                        .arg(key);
            return false;
        }
    }
    if (rule.freq.isEmpty()) {
        error = QStringLiteral("recurrence rule has no FREQ");
        return false;
    }
    if (rule.count >= 0 && rule.until.isValid()) {
        error = QStringLiteral("recurrence cannot have both COUNT and UNTIL");
        return false;
    }
    for (const auto& bd : rule.byDay) {
        if (bd.second != 0 && rule.freq != QStringLiteral("MONTHLY")
            && rule.freq != QStringLiteral("YEARLY")) {
            error = QStringLiteral("ordinal weekdays (like 2TU) need a "
                                   "monthly or yearly repeat");
            return false;
        }
    }
    if (!rule.bySetPos.isEmpty() && rule.byDay.isEmpty()
        && rule.byMonthDay.isEmpty() && rule.byMonth.isEmpty()) {
        error = QStringLiteral("BYSETPOS needs BYDAY, BYMONTHDAY or BYMONTH");
        return false;
    }
    std::sort(rule.byMonth.begin(), rule.byMonth.end());
    std::sort(rule.byMonthDay.begin(), rule.byMonthDay.end());
    return true;
}
QString canonicalRRule(const RRule& rule) {
    QStringList parts{QStringLiteral("FREQ=") + rule.freq};
    if (rule.interval != 1)
        parts.append(QStringLiteral("INTERVAL=%1").arg(rule.interval));
    if (!rule.byMonth.isEmpty()) {
        QStringList v;
        for (int m : rule.byMonth) v.append(QString::number(m));
        parts.append(QStringLiteral("BYMONTH=") + v.join(QLatin1Char(',')));
    }
    if (!rule.byDay.isEmpty()) {
        static const QStringList codes = {QStringLiteral("MO"), QStringLiteral("TU"),
            QStringLiteral("WE"), QStringLiteral("TH"), QStringLiteral("FR"),
            QStringLiteral("SA"), QStringLiteral("SU")};
        QStringList v;
        for (const auto& bd : rule.byDay)
            v.append((bd.second != 0 ? QString::number(bd.second) : QString())
                     + codes[bd.first - 1]);
        parts.append(QStringLiteral("BYDAY=") + v.join(QLatin1Char(',')));
    }
    if (!rule.byMonthDay.isEmpty()) {
        QStringList v;
        for (int d : rule.byMonthDay) v.append(QString::number(d));
        parts.append(QStringLiteral("BYMONTHDAY=") + v.join(QLatin1Char(',')));
    }
    if (!rule.bySetPos.isEmpty()) {
        QStringList v;
        for (int p : rule.bySetPos) v.append(QString::number(p));
        parts.append(QStringLiteral("BYSETPOS=") + v.join(QLatin1Char(',')));
    }
    if (rule.count >= 0)
        parts.append(QStringLiteral("COUNT=%1").arg(rule.count));
    else if (rule.until.isValid()) {
        // Keep a datetime boundary (it used to degrade to the bare
        // date, widening the series by up to a day on re-export).
        QString u = rule.until.toString(QStringLiteral("yyyyMMdd"));
        if (rule.untilTime.isValid())
            u += QLatin1Char('T')
               + rule.untilTime.toString(QStringLiteral("HHmmss"));
        parts.append(QStringLiteral("UNTIL=") + u);
    }
    if (rule.wkst != 1) {
        static const QStringList codes = {QStringLiteral("MO"), QStringLiteral("TU"),
            QStringLiteral("WE"), QStringLiteral("TH"), QStringLiteral("FR"),
            QStringLiteral("SA"), QStringLiteral("SU")};
        parts.append(QStringLiteral("WKST=") + codes[rule.wkst - 1]);
    }
    return parts.join(QLatin1Char(';'));
}
// Candidate dates inside one month from BYDAY/BYMONTHDAY. Both
// present = intersection (FREQ=MONTHLY;BYDAY=FR;BYMONTHDAY=13 is
// Friday the 13th). Neither = the DTSTART day-of-month, skipped in
// months too short for it (Jan 31 monthly skips February).
QList<QDate> monthCandidates(int year, int month, const RRule& rule,
                             int defaultDay) {
    const QDate first(year, month, 1);
    if (!first.isValid()) return {};
    const int dim = first.daysInMonth();
    QSet<QDate> byMonthDay, byDay;
    for (int md : rule.byMonthDay) {
        const int day = md > 0 ? md : dim + md + 1;
        if (day >= 1 && day <= dim) byMonthDay.insert(QDate(year, month, day));
    }
    for (const auto& bd : rule.byDay) {
        QList<QDate> matches;
        for (int d = 1; d <= dim; ++d) {
            const QDate date(year, month, d);
            if (date.dayOfWeek() == bd.first) matches.append(date);
        }
        if (bd.second == 0) {
            for (const QDate& d : matches) byDay.insert(d);
        } else {
            const int idx = bd.second > 0 ? bd.second - 1
                                          : matches.size() + bd.second;
            if (idx >= 0 && idx < matches.size()) byDay.insert(matches[idx]);
        }
    }
    QSet<QDate> result;
    if (!rule.byDay.isEmpty() && !rule.byMonthDay.isEmpty())
        result = byDay & byMonthDay;
    else if (!rule.byDay.isEmpty())
        result = byDay;
    else if (!rule.byMonthDay.isEmpty())
        result = byMonthDay;
    else if (defaultDay >= 1 && defaultDay <= dim)
        result.insert(QDate(year, month, defaultDay));
    QList<QDate> out(result.begin(), result.end());
    std::sort(out.begin(), out.end());
    return out;
}
// Candidate dates inside one YEAR for a YEARLY rule whose BYDAY
// carries an ordinal and which has no BYMONTH (batch753): the
// ordinal counts within the year, per RFC 5545 -- BYDAY=20MO is
// the 20th Monday of the year, BYDAY=-1FR its last Friday.
// Running the monthly ordinal in all 12 months instead made
// 20MO never occur after DTSTART and 2TU / -1FR fire monthly.
// With BYMONTH present the ordinal is month-scoped and
// monthCandidates above is the right expansion. Plain BYDAY
// entries still mean every such weekday of the year, and
// BYMONTHDAY intersects exactly as in monthCandidates.
QList<QDate> yearCandidates(int year, const RRule& rule) {
    const QDate first(year, 1, 1);
    if (!first.isValid()) return {};
    QSet<QDate> byDay, byMonthDay;
    for (const auto& bd : rule.byDay) {
        QList<QDate> matches;
        for (QDate d = first; d.year() == year; d = d.addDays(1))
            if (d.dayOfWeek() == bd.first) matches.append(d);
        if (bd.second == 0) {
            for (const QDate& d : matches) byDay.insert(d);
        } else {
            const int idx = bd.second > 0 ? bd.second - 1
                                          : matches.size() + bd.second;
            if (idx >= 0 && idx < matches.size()) byDay.insert(matches[idx]);
        }
    }
    for (int m = 1; m <= 12; ++m) {
        const int dim = QDate(year, m, 1).daysInMonth();
        for (int md : rule.byMonthDay) {
            const int day = md > 0 ? md : dim + md + 1;
            if (day >= 1 && day <= dim)
                byMonthDay.insert(QDate(year, m, day));
        }
    }
    const QSet<QDate> result = rule.byMonthDay.isEmpty()
        ? byDay : (byDay & byMonthDay);
    QList<QDate> out(result.begin(), result.end());
    std::sort(out.begin(), out.end());
    return out;
}
QList<QDate> applySetPos(QList<QDate> dates, const QList<int>& positions) {
    if (positions.isEmpty()) return dates;
    std::sort(dates.begin(), dates.end());
    QList<QDate> out;
    for (int pos : positions) {
        const int idx = pos > 0 ? pos - 1 : dates.size() + pos;
        if (idx >= 0 && idx < dates.size() && !out.contains(dates[idx]))
            out.append(dates[idx]);
    }
    std::sort(out.begin(), out.end());
    return out;
}
// All occurrence dates of `rule` starting at dtstart that fall in
// [from, to]. COUNT counts from DTSTART (including occurrences
// later removed by EXDATE, per RFC 5545); DTSTART itself is always
// the first occurrence. Work is capped; the cap is far beyond any
// rule the UI can create (COUNT itself is capped at 5000).
QList<QDate> expandDates(const QDate& dtstart, const QTime& eventTime,
                         const RRule& rule, const QDate& from,
                         const QDate& to) {
    QList<QDate> out;
    if (!dtstart.isValid() || from > to) return out;
    const QDate hardEnd = rule.until.isValid() ? qMin(to, rule.until) : to;
    auto withinUntil = [&](const QDate& d) {
        if (!rule.until.isValid() || d < rule.until) return true;
        if (d > rule.until) return false;
        return !rule.untilTime.isValid() || !eventTime.isValid()
            || eventTime <= rule.untilTime;
    };
    long long counted = 0;
    auto consider = [&](const QDate& d) -> bool { // false = stop entirely
        if (d < dtstart) return true;
        if (!withinUntil(d)) return d <= hardEnd;
        ++counted;
        if (rule.count >= 0 && counted > rule.count) return false;
        if (d >= from && d <= to && !out.contains(d)) out.append(d);
        return true;
    };
    // DTSTART is always occurrence #1, even if the BYxxx parts would
    // not generate it (RFC 5545 §3.8.5.2).
    if (!consider(dtstart)) return out;
    if (hardEnd < dtstart) return out;

    // Fast-forward the period index when COUNT does not force us to
    // count every occurrence from DTSTART.
    long long period = 0;
    if (rule.count < 0 && from > dtstart) {
        if (rule.freq == QStringLiteral("DAILY"))
            period = qMax(0LL, (dtstart.daysTo(from) / rule.interval) - 1);
        else if (rule.freq == QStringLiteral("WEEKLY"))
            period = qMax(0LL, (dtstart.daysTo(from) / (7LL * rule.interval)) - 1);
        else if (rule.freq == QStringLiteral("MONTHLY")) {
            const long long months = (from.year() - dtstart.year()) * 12LL
                + (from.month() - dtstart.month());
            period = qMax(0LL, months / rule.interval - 1);
        } else if (rule.freq == QStringLiteral("YEARLY"))
            period = qMax(0LL, (from.year() - dtstart.year()) / rule.interval - 1);
    }
    const long long kMaxPeriods = 60000;
    for (long long p = period; p < period + kMaxPeriods; ++p) {
        QList<QDate> candidates;
        QDate periodStart;
        if (rule.freq == QStringLiteral("DAILY")) {
            periodStart = dtstart.addDays(p * rule.interval);
            bool ok = true;
            if (!rule.byMonth.isEmpty()
                && !rule.byMonth.contains(periodStart.month())) ok = false;
            if (ok && !rule.byDay.isEmpty()) {
                ok = false;
                for (const auto& bd : rule.byDay)
                    if (bd.first == periodStart.dayOfWeek()) ok = true;
            }
            if (ok && !rule.byMonthDay.isEmpty()) {
                ok = false;
                const int dim = periodStart.daysInMonth();
                for (int md : rule.byMonthDay) {
                    const int day = md > 0 ? md : dim + md + 1;
                    if (periodStart.day() == day) ok = true;
                }
            }
            if (ok) candidates.append(periodStart);
            candidates = applySetPos(candidates, rule.bySetPos);
        } else if (rule.freq == QStringLiteral("WEEKLY")) {
            const int back = (dtstart.dayOfWeek() - rule.wkst + 7) % 7;
            periodStart = dtstart.addDays(-back + p * rule.interval * 7);
            QList<int> days;
            if (rule.byDay.isEmpty()) days.append(dtstart.dayOfWeek());
            else for (const auto& bd : rule.byDay)
                if (!days.contains(bd.first)) days.append(bd.first);
            for (int wd : days) {
                const QDate d = periodStart.addDays((wd - rule.wkst + 7) % 7);
                if (!rule.byMonth.isEmpty() && !rule.byMonth.contains(d.month()))
                    continue;
                if (!rule.byMonthDay.isEmpty()) {
                    bool ok = false;
                    const int dim = d.daysInMonth();
                    for (int md : rule.byMonthDay)
                        if (d.day() == (md > 0 ? md : dim + md + 1)) ok = true;
                    if (!ok) continue;
                }
                candidates.append(d);
            }
            candidates = applySetPos(candidates, rule.bySetPos);
        } else if (rule.freq == QStringLiteral("MONTHLY")) {
            const QDate base(dtstart.year(), dtstart.month(), 1);
            if (p * rule.interval > 120000) break; // year ~12000 guard
            const QDate month = base.addMonths(int(p * rule.interval));
            periodStart = month;
            if (rule.byMonth.isEmpty() || rule.byMonth.contains(month.month())) {
                candidates = monthCandidates(month.year(), month.month(),
                                             rule, dtstart.day());
                candidates = applySetPos(candidates, rule.bySetPos);
            }
        } else { // YEARLY
            const int year = dtstart.year() + int(p * rule.interval);
            periodStart = QDate(year, 1, 1);
            bool yearOrdinal = rule.byMonth.isEmpty();
            if (yearOrdinal) {
                yearOrdinal = false;
                for (const auto& bd : rule.byDay)
                    if (bd.second != 0) yearOrdinal = true;
            }
            if (yearOrdinal) {
                // Batch753: ordinal BYDAY with no BYMONTH counts
                // within the year, not within each month.
                candidates = yearCandidates(year, rule);
            } else {
                QList<int> months = rule.byMonth;
                if (months.isEmpty())
                    months = (rule.byDay.isEmpty()
                              && rule.byMonthDay.isEmpty())
                        ? QList<int>{dtstart.month()}
                        : QList<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
                for (int m : months)
                    candidates += monthCandidates(year, m, rule,
                                                  dtstart.day());
            }
            candidates = applySetPos(candidates, rule.bySetPos);
        }
        if (!periodStart.isValid() || periodStart > hardEnd.addDays(366))
            break;
        std::sort(candidates.begin(), candidates.end());
        bool stop = false;
        for (const QDate& d : candidates) {
            if (d == dtstart) continue; // already counted above
            if (!consider(d)) { stop = true; break; }
        }
        if (stop) break;
        if (periodStart > hardEnd && rule.freq != QStringLiteral("YEARLY"))
            break;
        if (rule.freq == QStringLiteral("YEARLY")
            && periodStart.year() > hardEnd.year())
            break;
    }
    std::sort(out.begin(), out.end());
    return out;
}
QString describeRule(const RRule& rule, const QDate& dtstart) {
    QString base;
    const QString unit = rule.freq == QStringLiteral("DAILY") ? QStringLiteral("day")
        : rule.freq == QStringLiteral("WEEKLY") ? QStringLiteral("week")
        : rule.freq == QStringLiteral("MONTHLY") ? QStringLiteral("month")
        : QStringLiteral("year");
    base = rule.interval == 1
        ? QStringLiteral("Every %1").arg(unit)
        : QStringLiteral("Every %1 %2s").arg(rule.interval).arg(unit);
    if (rule.freq == QStringLiteral("WEEKLY")) {
        QStringList days;
        if (rule.byDay.isEmpty()) days.append(weekdayName(dtstart.dayOfWeek()));
        else for (const auto& bd : rule.byDay) days.append(weekdayName(bd.first));
        base += QStringLiteral(" on ") + days.join(QStringLiteral(", "));
    } else if (rule.freq == QStringLiteral("MONTHLY")) {
        if (!rule.byDay.isEmpty() && rule.byDay.first().second != 0) {
            const int ord = rule.byDay.first().second;
            const QString ordText = ord == -1 ? QStringLiteral("last")
                : ord == 1 ? QStringLiteral("first")
                : ord == 2 ? QStringLiteral("second")
                : ord == 3 ? QStringLiteral("third")
                : ord == 4 ? QStringLiteral("fourth")
                : QStringLiteral("%1th").arg(ord);
            base += QStringLiteral(" on the %1 %2")
                        .arg(ordText, weekdayName(rule.byDay.first().first));
        } else if (!rule.byMonthDay.isEmpty()) {
            QStringList days;
            for (int d : rule.byMonthDay)
                days.append(d == -1 ? QStringLiteral("last day")
                                    : QStringLiteral("day %1").arg(d));
            base += QStringLiteral(" on ") + days.join(QStringLiteral(", "));
        } else {
            base += QStringLiteral(" on day %1").arg(dtstart.day());
        }
    } else if (rule.freq == QStringLiteral("YEARLY")) {
        // Batch753: an ordinal BYDAY with no BYMONTH is the nth
        // weekday of the YEAR; naming DTSTART's month/day instead
        // described a different series than the one expanded.
        const auto ordinal = std::find_if(
            rule.byDay.begin(), rule.byDay.end(),
            [](const QPair<int, int>& bd) { return bd.second != 0; });
        if (rule.byMonth.isEmpty() && ordinal != rule.byDay.end()) {
            const int ord = ordinal->second;
            QString ordText;
            if (ord == -1) ordText = QStringLiteral("last");
            else if (ord == 1) ordText = QStringLiteral("first");
            else if (ord == 2) ordText = QStringLiteral("second");
            else if (ord == 3) ordText = QStringLiteral("third");
            else if (ord < 0)
                ordText = QStringLiteral("%1th last").arg(-ord);
            else {
                const int tens = ord % 100;
                const QString suffix =
                    (tens >= 11 && tens <= 13) ? QStringLiteral("th")
                    : ord % 10 == 1 ? QStringLiteral("st")
                    : ord % 10 == 2 ? QStringLiteral("nd")
                    : ord % 10 == 3 ? QStringLiteral("rd")
                                    : QStringLiteral("th");
                ordText = QString::number(ord) + suffix;
            }
            static const QStringList fullNames = {
                QStringLiteral("Monday"), QStringLiteral("Tuesday"),
                QStringLiteral("Wednesday"), QStringLiteral("Thursday"),
                QStringLiteral("Friday"), QStringLiteral("Saturday"),
                QStringLiteral("Sunday")};
            base += QStringLiteral(" on the %1 %2 of the year")
                        .arg(ordText, fullNames[ordinal->first - 1]);
        } else {
            base += QStringLiteral(" on %1")
                        .arg(dtstart.toString(QStringLiteral("d MMMM")));
        }
    }
    if (rule.count >= 0)
        base += QStringLiteral(" · %1 time%2")
                    .arg(rule.count)
                    .arg(rule.count == 1 ? QString() : QStringLiteral("s"));
    else if (rule.until.isValid())
        base += QStringLiteral(" · until %1")
                    .arg(rule.until.toString(QStringLiteral("d MMM yyyy")));
    return base;
}
} // namespace

bool CalendarBackend::masterOn() const { return calendarsMasterOn(); }
bool CalendarBackend::ensureLoaded() const {
    if (m_loaded) return true;
    if (!calendarsMasterOn()) { m_error = kCalendarsOffNote; return false; }
    for (const QVariant& v : loadList(QStringLiteral("events.json")))
        m_events << normalize(v.toMap());
    std::sort(m_events.begin(), m_events.end(), eventLess);
    // Flag first: loadSyncState() reads accountConfigured(), whose
    // gated accountServer() would re-enter ensureLoaded().
    m_loaded = true;
    loadSyncState();
    if (m_error == kCalendarsOffNote) m_error.clear();
    return true;
}
QVariantList CalendarBackend::events() const {
    if (!calendarsMasterOn() || !ensureLoaded()) return {};
    return m_events;
}
CalendarBackend::CalendarBackend(QObject* parent) : QObject(parent) {
    // Master OFF: do not even read events.json / caldav.json.
    if (!calendarsMasterOn()) { m_error = kCalendarsOffNote; return; }
    ensureLoaded();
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
    // 0 for an invalid year/month: inventing 30 let callers clamp a
    // day-of-month into a date that does not exist (Feb 30).
    return first.isValid() ? first.daysInMonth() : 0;
}
QVariantList CalendarBackend::monthGrid(int year, int month, int firstDay) const {
    QDate first(year, month, 1);
    if (!first.isValid()) return {};
    const int fd = (firstDay >= 1 && firstDay <= 7) ? firstDay : 1;
    const QDate start = first.addDays(-((first.dayOfWeek() - fd + 7) % 7));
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
QVariantList CalendarBackend::weekDates(const QString& date, int firstDay) const {
    const QDate d = parseGridDate(date);
    // Invalid input is a blank week (same 7-entry shape the views
    // index into), never the current week silently substituted.
    const int fd = (firstDay >= 1 && firstDay <= 7) ? firstDay : 1;
    const QDate monday = d.isValid()
        ? d.addDays(-((d.dayOfWeek() - fd + 7) % 7)) : QDate();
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
    const QDate d = parseGridDate(date);
    // Invalid date: empty, never the input echoed verbatim into a
    // label/accessible name. The format is a short view literal
    // ("dddd, d MMMM yyyy"); refuse an unbounded one instead of
    // expanding it whole on the GUI thread.
    if (!d.isValid() || format.isEmpty() || format.size() > 64)
        return QString();
    return d.toString(format);
}
QVariantList CalendarBackend::eventsInRange(const QString& from,
                                            const QString& to) const {
    if (!calendarsMasterOn() || !ensureLoaded()) return {};
    const QDate fromDate = QDate::fromString(from, Qt::ISODate);
    const QDate toDate = QDate::fromString(to, Qt::ISODate);
    if (!fromDate.isValid() || !toDate.isValid() || fromDate > toDate)
        return {};
    // Bound the work: views never ask for more than a year at once;
    // upcoming() asks for two. Wider ranges are clamped, not faked.
    const QDate end = qMin(toDate, fromDate.addDays(366 * 5));
    // Overrides replace their master's occurrence on originalDate.
    QSet<QString> overridden; // "seriesId|originalDate"
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        const QString rid = m.value(QStringLiteral("recurrenceId")).toString();
        if (!rid.isEmpty())
            overridden.insert(rid + QLatin1Char('|')
                              + m.value(QStringLiteral("originalDate")).toString());
    }
    QVariantList out;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        const QDate date = QDate::fromString(
            m.value(QStringLiteral("date")).toString(), Qt::ISODate);
        if (!date.isValid()) continue;
        const QString rruleText = m.value(QStringLiteral("rrule")).toString();
        const bool isOverride =
            !m.value(QStringLiteral("recurrenceId")).toString().isEmpty();
        // An occurrence occupies [occ, occ + span]; it belongs in
        // the range when those days overlap it, so a multi-day
        // event shows on every day it covers (eventsOn per cell).
        const int span = spanExtraDays(m);
        auto overlaps = [&](const QDate& occ) {
            return occ <= end && occ.addDays(span) >= fromDate;
        };
        auto emitOccurrence = [&](const QDate& occ, bool recurring) {
            QVariantMap o = m;
            o[QStringLiteral("date")] = occ.toString(Qt::ISODate);
            // Occurrence-relative end (a recurring master's stored
            // endDate is anchored to the series start).
            o[QStringLiteral("endDate")] = span > 0
                ? occ.addDays(span).toString(Qt::ISODate) : QString();
            o[QStringLiteral("spanDays")] = span + 1;
            o[QStringLiteral("isMultiDay")] = span > 0;
            o[QStringLiteral("seriesId")] = isOverride
                ? m.value(QStringLiteral("recurrenceId")).toString()
                : m.value(QStringLiteral("id")).toString();
            o[QStringLiteral("seriesDate")] =
                m.value(QStringLiteral("date")).toString();
            o[QStringLiteral("occurrenceDate")] = occ.toString(Qt::ISODate);
            o[QStringLiteral("isRecurring")] = recurring;
            o[QStringLiteral("isOccurrence")] = recurring && !isOverride;
            o[QStringLiteral("isOverride")] = isOverride;
            out.append(o);
        };
        if (isOverride || rruleText.isEmpty()) {
            if (overlaps(date)) emitOccurrence(date, isOverride);
            continue;
        }
        RRule rule; QString error;
        if (!parseRRule(rruleText, rule, error)) {
            // A stored rule that no longer parses (hand-edited file):
            // show the master once on its date rather than vanishing.
            if (overlaps(date)) emitOccurrence(date, false);
            continue;
        }
        const QTime eventTime = QTime::fromString(
            m.value(QStringLiteral("time")).toString(), QStringLiteral("HH:mm"));
        const QStringList exdates =
            m.value(QStringLiteral("exdates")).toStringList();
        const QString id = m.value(QStringLiteral("id")).toString();
        // Widen the expansion window backwards by the span so an
        // occurrence that started before the range but is still
        // running is found; overlaps() trims the rest.
        for (const QDate& occ : expandDates(date, eventTime, rule,
                                            fromDate.addDays(-span), end)) {
            if (!overlaps(occ)) continue;
            const QString iso = occ.toString(Qt::ISODate);
            if (exdates.contains(iso)) continue;              // EXDATE
            if (overridden.contains(id + QLatin1Char('|') + iso)) continue;
            emitOccurrence(occ, true);
        }
    }
    std::sort(out.begin(), out.end(), eventLess);
    return out;
}
QVariantList CalendarBackend::eventsOn(const QString& date) const {
    QVariantList out = eventsInRange(date, date);
    const QDate view = QDate::fromString(date, Qt::ISODate);
    // Annotate which day of a multi-day span this view is showing,
    // so pills can mark continuations ("day 2 of 3") honestly.
    for (QVariant& v : out) {
        QVariantMap o = v.toMap();
        const QDate start = QDate::fromString(
            o.value(QStringLiteral("date")).toString(), Qt::ISODate);
        const int span = o.value(QStringLiteral("spanDays")).toInt() - 1;
        const int index = (start.isValid() && view.isValid())
            ? qBound(0, int(start.daysTo(view)), qMax(0, span)) : 0;
        o[QStringLiteral("viewDate")] = date;
        o[QStringLiteral("spanIndex")] = index;
        o[QStringLiteral("isSpanStart")] = index == 0;
        o[QStringLiteral("isSpanEnd")] = index >= span;
        v = o;
    }
    return out;
}
int CalendarBackend::daysBetween(const QString& from,
                                 const QString& to) const {
    const QDate a = parseGridDate(from);
    const QDate b = parseGridDate(to);
    return (a.isValid() && b.isValid()) ? int(a.daysTo(b)) : 0;
}
QVariantList CalendarBackend::upcoming(const QString& fromDate, int limit) const {
    const QDate from = QDate::fromString(fromDate, Qt::ISODate);
    if (!from.isValid()) return {};
    QVariantList out = eventsInRange(
        fromDate, from.addDays(731).toString(Qt::ISODate));
    if (limit > 0 && out.size() > limit) out = out.mid(0, limit);
    return out;
}
// Backend batch883: search compared contains(CaseInsensitive)
// only, so an unaccented query never found an accented event
// -- "cafe" missed "Café with Zoë", "sao paulo" missed the
// São Paulo location, and a composed query missed a decomposed
// stored title (and vice versa). Fold both sides the way macOS
// Calendar search does: case-fold, decompose (NFD) and drop
// combining marks after Latin letters only (a Hindi/Thai mark
// is part of the word, never stripped), and expand the Latin
// letters that have no decomposition. Substring semantics and
// the searched fields are unchanged.
static QString eventSearchKey(const QString& in) {
    const QString decomposed =
        in.trimmed().toCaseFolded().normalized(
            QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    ushort lastBase = 0;
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing) {
            const bool latinBase =
                (lastBase >= 0x41 && lastBase <= 0x5a)
                || (lastBase >= 0x61 && lastBase <= 0x7a)
                || (lastBase >= 0xc0 && lastBase <= 0x24f)
                || (lastBase >= 0x1e00 && lastBase <= 0x1eff)
                || (lastBase >= 0xff21 && lastBase <= 0xff5a);
            if (latinBase) continue;
            out += c;
            continue;
        }
        lastBase = c.unicode();
        switch (c.unicode()) {
        case 0x00e6: out += QStringLiteral("ae"); break; // æ
        case 0x0153: out += QStringLiteral("oe"); break; // œ
        case 0x00df: out += QStringLiteral("ss"); break; // ß
        case 0x00f8: out += QLatin1Char('o'); break;     // ø
        case 0x0111: out += QLatin1Char('d'); break;     // đ
        case 0x0142: out += QLatin1Char('l'); break;     // ł
        case 0x00fe: out += QStringLiteral("th"); break; // þ
        case 0x00f0: out += QLatin1Char('d'); break;     // ð
        case 0x0131: out += QLatin1Char('i'); break;     // ı
        default: out += c; break;
        }
    }
    return out;
}
QVariantList CalendarBackend::search(const QString& query) const {
    if (!calendarsMasterOn() || !ensureLoaded()) return {};
    const QString q = eventSearchKey(query);
    // Empty, or a query of only combining marks (folds to
    // nothing): no hits, never everything (contains("") is
    // always true).
    if (q.isEmpty()) return {};
    // One hit per series (not per occurrence), dated at its next
    // occurrence from today when one exists within two years.
    QVariantList out;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (!eventSearchKey(m.value(QStringLiteral("title")).toString()).contains(q)
            && !eventSearchKey(m.value(QStringLiteral("location")).toString()).contains(q)
            && !eventSearchKey(m.value(QStringLiteral("notes")).toString()).contains(q))
            continue;
        QVariantMap hit = m;
        const QString rruleText = m.value(QStringLiteral("rrule")).toString();
        hit[QStringLiteral("seriesId")] =
            m.value(QStringLiteral("recurrenceId")).toString().isEmpty()
                ? m.value(QStringLiteral("id")).toString()
                : m.value(QStringLiteral("recurrenceId")).toString();
        hit[QStringLiteral("seriesDate")] =
            m.value(QStringLiteral("date")).toString();
        hit[QStringLiteral("isRecurring")] = !rruleText.isEmpty();
        hit[QStringLiteral("isOverride")] =
            !m.value(QStringLiteral("recurrenceId")).toString().isEmpty();
        hit[QStringLiteral("isOccurrence")] = false;
        hit[QStringLiteral("occurrenceDate")] =
            m.value(QStringLiteral("date")).toString();
        const int span = spanExtraDays(m);
        hit[QStringLiteral("spanDays")] = span + 1;
        hit[QStringLiteral("isMultiDay")] = span > 0;
        if (span == 0) hit[QStringLiteral("endDate")] = QString();
        if (!rruleText.isEmpty()) {
            const QDate start = QDate::fromString(
                m.value(QStringLiteral("date")).toString(), Qt::ISODate);
            RRule rule; QString error;
            if (start.isValid() && parseRRule(rruleText, rule, error)) {
                // Include an occurrence still running today even
                // though it started before today (multi-day span).
                const QDate todayDate = QDate::currentDate();
                const QDate from = qMax(start, todayDate.addDays(-span));
                const QList<QDate> next = expandDates(
                    start,
                    QTime::fromString(m.value(QStringLiteral("time")).toString(),
                                      QStringLiteral("HH:mm")),
                    rule, from, from.addDays(731));
                const QStringList exdates =
                    m.value(QStringLiteral("exdates")).toStringList();
                for (const QDate& d : next) {
                    if (d.addDays(span) < todayDate) continue; // over
                    const QString iso = d.toString(Qt::ISODate);
                    if (exdates.contains(iso)) continue;
                    hit[QStringLiteral("date")] = iso;
                    hit[QStringLiteral("occurrenceDate")] = iso;
                    hit[QStringLiteral("endDate")] = span > 0
                        ? d.addDays(span).toString(Qt::ISODate) : QString();
                    hit[QStringLiteral("isOccurrence")] = true;
                    break;
                }
            }
        }
        out.append(hit);
        if (out.size() >= 30) break;
    }
    std::sort(out.begin(), out.end(), eventLess);
    return out;
}
QString CalendarBackend::describeRecurrence(const QString& rrule,
                                            const QString& date) const {
    if (rrule.trimmed().isEmpty()) return QString();
    RRule rule; QString error;
    if (!parseRRule(rrule, rule, error)) return error;
    const QDate d = QDate::fromString(date, Qt::ISODate);
    return describeRule(rule, d.isValid() ? d : QDate::currentDate());
}
QString CalendarBackend::validateRecurrence(const QString& rrule,
                                            const QString& date) const {
    if (rrule.trimmed().isEmpty()) return QString();
    RRule rule; QString error;
    if (!parseRRule(rrule, rule, error)) return error;
    const QDate d = QDate::fromString(date, Qt::ISODate);
    if (rule.until.isValid() && d.isValid() && rule.until < d)
        return QStringLiteral("Repeat end date is before the event date.");
    return QString();
}
bool CalendarBackend::hasEvents(const QString& date) const { return !eventsOn(date).isEmpty(); }

namespace {
// --- time-zone picker helpers -------------------------------------
// Stored date/time are local wall time; the editor fields are wall
// time in the event's tzid ("" = local). These convert between the
// two without ever guessing an unrecognised zone name.
enum class WallKind { Ordinary, Gap, Ambiguous };
// Qt can normalize a skipped wall time and choose either side of a
// repeated hour. Round-trip the wall reading and choose the later
// occurrence explicitly so the editor, conversion and save agree.
WallKind classifyWall(const QDate& date, const QTime& time,
                      const QTimeZone& zone, QDateTime& instant) {
    instant = QDateTime(date, time, zone);
    if (!instant.isValid() || instant.date() != date || instant.time() != time)
        return WallKind::Gap;
    for (const qint64 delta : {-7200, -3600, -1800, 1800, 3600, 7200}) {
        const QDateTime other = instant.addSecs(delta).toTimeZone(zone);
        if (other.date() == date && other.time() == time) {
            if (other > instant) instant = other;
            return WallKind::Ambiguous;
        }
    }
    return WallKind::Ordinary;
}
QString gapError(const QString& which, const QTime& time,
                 const QString& tzid) {
    return QStringLiteral(
        "%1 %2 doesn't exist in %3 that day — clocks jump forward "
        "over it. Pick a different %4 time.")
        .arg(which, time.toString(QStringLiteral("HH:mm")), tzid,
             which.toLower());
}
} // namespace

QVariantList CalendarBackend::timeZones() const {
    static const QVariantList cached = [] {
        QVariantList out;
        for (const QByteArray& raw : QTimeZone::availableTimeZoneIds()) {
            const QString id = QString::fromUtf8(raw);
            // Hide tzdata plumbing, same rule as Clock's Add City:
            // real IANA city/region zones only, UTC stays.
            if (!id.contains(QLatin1Char('/'))
                && id != QStringLiteral("UTC"))
                continue;
            if (id.startsWith(QStringLiteral("Etc/"))
                || id.startsWith(QStringLiteral("posix/"))
                || id.startsWith(QStringLiteral("right/")))
                continue;
            QString city = id.section(QLatin1Char('/'), -1);
            city.replace(QLatin1Char('_'), QLatin1Char(' '));
            QVariantMap row;
            row[QStringLiteral("id")] = id;
            row[QStringLiteral("label")] = id == QStringLiteral("UTC")
                ? QStringLiteral("UTC")
                : city + QStringLiteral(" — ") + id;
            out << row;
        }
        std::sort(out.begin(), out.end(),
                  [](const QVariant& a, const QVariant& b) {
                      return a.toMap().value(QStringLiteral("label"))
                                 .toString()
                           < b.toMap().value(QStringLiteral("label"))
                                 .toString();
                  });
        return out;
    }();
    return cached;
}
QString CalendarBackend::localTimeZoneId() const {
    return QString::fromUtf8(QTimeZone::systemTimeZoneId());
}
QString CalendarBackend::timeZoneLabel(const QString& tzid) const {
    const QString name = tzid.trimmed();
    if (name.isEmpty())
        return QStringLiteral("Local (%1)").arg(localTimeZoneId());
    if (ICal::resolveTimeZone(name).isValid()) return name;
    return name + QStringLiteral(" (unrecognised)");
}
QString CalendarBackend::wallTimeIssue(const QString& date,
                                       const QString& time,
                                       const QString& tzid) const {
    const QString name = tzid.trimmed();
    const QDate d = QDate::fromString(date.trimmed(), Qt::ISODate);
    const QTime t = QTime::fromString(time.trimmed(),
                                      QStringLiteral("HH:mm"));
    if (!d.isValid() || !t.isValid()) return QString();
    if (!name.isEmpty() && !ICal::resolveTimeZone(name).isValid())
        return QStringLiteral(
            "“%1” isn't a recognised time zone, so times are kept "
            "exactly as shown and the name is preserved on export.")
            .arg(name);
    const QTimeZone zone = name.isEmpty() ? QTimeZone::systemTimeZone()
                                          : ICal::resolveTimeZone(name);
    const QString shown = name.isEmpty() ? localTimeZoneId() : name;
    QDateTime instant;
    switch (classifyWall(d, t, zone, instant)) {
    case WallKind::Gap:
        return gapError(QStringLiteral("Start"), t, shown);
    case WallKind::Ambiguous:
        return QStringLiteral(
            "%1 happens twice in %2 that day — clocks go back. "
            "The second one (%3) will be used.")
            .arg(t.toString(QStringLiteral("HH:mm")), shown,
                 instant.timeZoneAbbreviation());
    case WallKind::Ordinary:
        return QString();
    }
    return QString();
}
QVariantMap CalendarBackend::convertWallTime(const QString& date,
                                             const QString& time,
                                             const QString& fromTzid,
                                             const QString& toTzid) const {
    QVariantMap out;
    const QDate d = QDate::fromString(date.trimmed(), Qt::ISODate);
    const QTime t = QTime::fromString(time.trimmed(),
                                      QStringLiteral("HH:mm"));
    const QString from = fromTzid.trimmed(), to = toTzid.trimmed();
    auto fail = [&out](const QString& error) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = error;
        return out;
    };
    if (!d.isValid() || !t.isValid())
        return fail(QStringLiteral("That date/time is not valid."));
    if (!from.isEmpty() && !ICal::resolveTimeZone(from).isValid())
        return fail(QStringLiteral(
            "“%1” isn't a recognised time zone, so its times "
            "can't be converted.").arg(from));
    if (!to.isEmpty() && !ICal::resolveTimeZone(to).isValid())
        return fail(QStringLiteral(
            "“%1” isn't a recognised time zone.").arg(to));
    const QTimeZone fromZone = from.isEmpty()
        ? QTimeZone::systemTimeZone() : ICal::resolveTimeZone(from);
    QDateTime instant;
    if (classifyWall(d, t, fromZone, instant) == WallKind::Gap)
        return fail(gapError(QStringLiteral("Start"), t,
                             from.isEmpty() ? localTimeZoneId() : from));
    const QDateTime shown = to.isEmpty()
        ? instant.toLocalTime()
        : instant.toTimeZone(ICal::resolveTimeZone(to));
    out[QStringLiteral("ok")] = true;
    out[QStringLiteral("date")] = shown.date().toString(Qt::ISODate);
    out[QStringLiteral("time")] =
        shown.time().toString(QStringLiteral("HH:mm"));
    out[QStringLiteral("error")] = QString();
    return out;
}

bool CalendarBackend::validate(const QString& title, const QString& date,
                               const QString& time, const QString& endTime,
                               const QString& endDate, const QString& tzid,
                               QVariantMap& fields) {
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the event a title."); emit changed(); return false;
    }
    const QDate startDate = QDate::fromString(date, Qt::ISODate);
    if (!startDate.isValid()) {
        m_error = QStringLiteral("That date is not valid (use YYYY-MM-DD).");
        emit changed(); return false;
    }
    // endDate is the last day (inclusive); empty or same-day means
    // a single-day event and is stored as "".
    QDate lastDate;
    if (!endDate.trimmed().isEmpty()) {
        lastDate = QDate::fromString(endDate.trimmed(), Qt::ISODate);
        if (!lastDate.isValid()) {
            m_error = QStringLiteral(
                "That end date is not valid (use YYYY-MM-DD).");
            emit changed(); return false;
        }
        if (lastDate < startDate) {
            m_error = QStringLiteral("End date is before the start date.");
            emit changed(); return false;
        }
        if (startDate.daysTo(lastDate) > 3662) {
            m_error = QStringLiteral(
                "Events can span at most about ten years.");
            emit changed(); return false;
        }
    }
    const bool multiDay = lastDate.isValid() && lastDate > startDate;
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
        // Overnight / multi-day: the end clock time may be earlier
        // than the start when the end DATE is later.
        if (!end.isValid() || start.isValid() == false
            || (end <= start && !multiDay)) {
            m_error = QStringLiteral("End time must be after the start (like 10:30).");
            emit changed(); return false;
        }
    }
    const bool endGiven = end.isValid();
    if (start.isValid() && !end.isValid())
        end = start >= QTime(23, 0) ? QTime(23, 59) : start.addSecs(3600);
    fields[QStringLiteral("title")] = title.trimmed();
    fields[QStringLiteral("allDay")] = !start.isValid();
    const QString zoneName = tzid.trimmed();
    const QTimeZone zone = ICal::resolveTimeZone(zoneName);
    if (!start.isValid() || zoneName.isEmpty() || !zone.isValid()) {
        // All-day (a DATE has no zone), local/floating, or an
        // unrecognised zone name kept verbatim: the wall fields
        // are stored exactly as entered.
        fields[QStringLiteral("date")] = date;
        fields[QStringLiteral("endDate")] = multiDay
            ? lastDate.toString(Qt::ISODate) : QString();
        fields[QStringLiteral("time")] = start.isValid()
            ? start.toString(QStringLiteral("HH:mm")) : QString();
        fields[QStringLiteral("endTime")] = end.isValid()
            ? end.toString(QStringLiteral("HH:mm")) : QString();
        fields[QStringLiteral("tzid")] =
            start.isValid() ? zoneName : QString();
        return true;
    }
    // Named zone: the fields are wall time in that zone; storage
    // is the same instant in local wall time (export converts
    // back). A gap wall time is refused, never shifted silently.
    QDateTime startInstant;
    if (classifyWall(startDate, start, zone, startInstant)
            == WallKind::Gap) {
        m_error = gapError(QStringLiteral("Start"), start, zoneName);
        emit changed(); return false;
    }
    QDateTime endInstant;
    if (endGiven) {
        const QDate endWallDate = multiDay ? lastDate : startDate;
        if (classifyWall(endWallDate, end, zone, endInstant)
                == WallKind::Gap) {
            m_error = gapError(QStringLiteral("End"), end, zoneName);
            emit changed(); return false;
        }
    } else {
        // Default duration is a real hour, even across a DST jump
        // (the wall-clock default above could land in the gap).
        endInstant = startInstant.addSecs(3600);
    }
    if (endInstant <= startInstant) {
        m_error = QStringLiteral(
            "End time must be after the start (like 10:30).");
        emit changed(); return false;
    }
    const QDateTime localStart = startInstant.toLocalTime();
    const QDateTime localEnd = endInstant.toLocalTime();
    fields[QStringLiteral("date")] =
        localStart.date().toString(Qt::ISODate);
    fields[QStringLiteral("endDate")] =
        localEnd.date() > localStart.date()
            ? localEnd.date().toString(Qt::ISODate) : QString();
    fields[QStringLiteral("time")] =
        localStart.time().toString(QStringLiteral("HH:mm"));
    fields[QStringLiteral("endTime")] =
        localEnd.time().toString(QStringLiteral("HH:mm"));
    fields[QStringLiteral("tzid")] = zoneName;
    return true;
}
bool CalendarBackend::validateRecurrenceFields(const QString& rrule,
                                               const QString& date,
                                               const QStringList& exdates,
                                               QVariantMap& fields) {
    const QString err = validateRecurrence(rrule, date);
    if (!err.isEmpty()) { m_error = err; emit changed(); return false; }
    QString canonical;
    if (!rrule.trimmed().isEmpty()) {
        RRule rule; QString parseError;
        parseRRule(rrule, rule, parseError); // validated above
        canonical = canonicalRRule(rule);
    }
    QStringList cleanExdates;
    for (const QString& d : exdates) {
        if (!QDate::fromString(d, Qt::ISODate).isValid()) {
            m_error = QStringLiteral("Skipped date '%1' is not a valid date.").arg(d);
            emit changed(); return false;
        }
        if (!cleanExdates.contains(d)) cleanExdates.append(d);
    }
    std::sort(cleanExdates.begin(), cleanExdates.end());
    fields[QStringLiteral("rrule")] = canonical;
    fields[QStringLiteral("exdates")] = cleanExdates;
    return true;
}
QString CalendarBackend::alertLabel(int alertMinutes) const {
    if (alertMinutes == -1) return QStringLiteral("None");
    if (alertMinutes == 0) return QStringLiteral("At time of event");
    if (alertMinutes < 0 || alertMinutes > 40320) return QString();
    if (alertMinutes == 60) return QStringLiteral("1 hour before");
    if (alertMinutes == 1440) return QStringLiteral("1 day before");
    if (alertMinutes % 1440 == 0)
        return QStringLiteral("%1 days before").arg(alertMinutes / 1440);
    if (alertMinutes % 60 == 0)
        return QStringLiteral("%1 hours before").arg(alertMinutes / 60);
    return QStringLiteral("%1 minutes before").arg(alertMinutes);
}
bool CalendarBackend::alertDaemonRunning() const {
#ifdef GLASS_HAVE_QTDBUS
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    // ListNames, deliberately not isServiceRegistered: checking
    // must never D-Bus-activate the daemon (same rule as Clock).
    const QDBusMessage reply = bus.call(
        QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"),
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("ListNames")),
        QDBus::Block, 300);
    if (reply.type() != QDBusMessage::ReplyMessage
        || reply.arguments().isEmpty())
        return false;
    return reply.arguments().first().toStringList()
        .contains(QStringLiteral("org.glassos.CalendarDaemon"));
#else
    return false;
#endif
}
namespace {
bool validAlertMinutes(int alertMinutes) {
    return alertMinutes >= -1 && alertMinutes <= 40320;
}
} // namespace
QString CalendarBackend::addEventEx(const QString& title, const QString& date,
                                    const QString& time, const QString& endTime,
                                    const QString& location, const QString& notes,
                                    const QString& color, const QString& rrule,
                                    const QStringList& exdates,
                                    const QString& endDate,
                                    int alertMinutes,
                                    const QString& tzid) {
    if (!calendarsMasterOn()) {
        m_error = kCalendarsOffNote; emit changed(); return QString();
    }
    ensureLoaded();
    QVariantMap m;
    if (!validate(title, date, time, endTime, endDate, tzid, m))
        return QString();
    if (!validateRecurrenceFields(rrule, date, exdates, m)) return QString();
    if (!validAlertMinutes(alertMinutes)) {
        m_error = QStringLiteral(
            "Alert must be none, or between at the event and 4 weeks before.");
        emit changed();
        return QString();
    }
    m[QStringLiteral("alertMinutes")] = alertMinutes;
    const QString now = QDateTime::currentDateTime().toString(Qt::ISODate);
    m[QStringLiteral("id")] = newId();
    m[QStringLiteral("location")] = location.trimmed();
    m[QStringLiteral("notes")] = notes.trimmed();
    m[QStringLiteral("color")] = colors().contains(color) ? color : QStringLiteral("blue");
    m[QStringLiteral("recurrenceId")] = QString();
    m[QStringLiteral("originalDate")] = QString();
    m[QStringLiteral("created")] = now;
    m[QStringLiteral("updated")] = now;
    // New events land in the default CalDAV calendar when one is
    // configured (and push on next sync); otherwise purely local.
    const QString defaultCal = defaultCalendarHref();
    if (!defaultCal.isEmpty()) {
        m[QStringLiteral("calendarHref")] = defaultCal;
        m[QStringLiteral("uid")] = newId();
        m[QStringLiteral("dirty")] = true;
        for (const QVariant& c : m_calendars)
            if (c.toMap().value(QStringLiteral("href")).toString() == defaultCal)
                m[QStringLiteral("calendarName")] =
                    c.toMap().value(QStringLiteral("name")).toString();
    }
    m_events << normalize(m);
    persist();
    return m_error.isEmpty() ? m.value(QStringLiteral("id")).toString() : QString();
}
QString CalendarBackend::addEvent(const QString& title, const QString& date,
                                  const QString& time, const QString& endTime,
                                  const QString& location, const QString& notes,
                                  const QString& color) {
    return addEventEx(title, date, time, endTime, location, notes, color,
                      QString(), QStringList(), QString());
}
bool CalendarBackend::updateEventEx(const QString& id, const QString& title,
                                    const QString& date, const QString& time,
                                    const QString& endTime,
                                    const QString& location,
                                    const QString& notes, const QString& color,
                                    const QString& rrule,
                                    const QStringList& exdates,
                                    const QString& scope,
                                    const QString& occurrenceDate,
                                    const QString& endDate,
                                    int alertMinutes,
                                    const QString& tzid) {
    if (!calendarsMasterOn()) {
        m_error = kCalendarsOffNote; emit changed(); return false;
    }
    ensureLoaded();
    QVariantMap fields;
    if (!validate(title, date, time, endTime, endDate, tzid, fields))
        return false;
    if (!validateRecurrenceFields(rrule, date, exdates, fields)) return false;
    if (!validAlertMinutes(alertMinutes)) {
        m_error = QStringLiteral(
            "Alert must be none, or between at the event and 4 weeks before.");
        emit changed();
        return false;
    }
    const QString now = QDateTime::currentDateTime().toString(Qt::ISODate);
    auto applyFields = [&](QVariantMap& m, bool withRecurrence) {
        for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
            if (!withRecurrence
                && (it.key() == QStringLiteral("rrule")
                    || it.key() == QStringLiteral("exdates")))
                continue;
            m[it.key()] = it.value();
        }
        m[QStringLiteral("location")] = location.trimmed();
        m[QStringLiteral("notes")] = notes.trimmed();
        m[QStringLiteral("color")] =
            colors().contains(color) ? color : QStringLiteral("blue");
        // Applies at every scope: series, single-occurrence
        // override, and the split-off following series alike.
        m[QStringLiteral("alertMinutes")] = alertMinutes;
        m[QStringLiteral("tzid")] = fields.value(QStringLiteral("tzid"));
        m[QStringLiteral("updated")] = now;
        markDirty(m);
    };
    for (int i = 0; i < m_events.size(); ++i) {
        QVariantMap m = m_events[i].toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        const bool isOverride =
            !m.value(QStringLiteral("recurrenceId")).toString().isEmpty();
        const bool recurring =
            !m.value(QStringLiteral("rrule")).toString().isEmpty();
        const QDate occ = QDate::fromString(occurrenceDate, Qt::ISODate);
        const QDate masterDate = QDate::fromString(
            m.value(QStringLiteral("date")).toString(), Qt::ISODate);

        if (isOverride || !recurring || scope == QStringLiteral("series")
            || !occ.isValid()) {
            // Whole series (or a plain event / an override itself).
            // Moving the series start shifts exceptions and override
            // anchors by the same delta so they keep pointing at the
            // same relative occurrences.
            // Stored local start (fields), not the entered zone-wall
            // date: the two can differ by a day with no real move.
            const QDate newDate = QDate::fromString(
                fields.value(QStringLiteral("date")).toString(),
                Qt::ISODate);
            if (recurring && masterDate.isValid() && newDate.isValid()
                && newDate != masterDate) {
                const qint64 delta = masterDate.daysTo(newDate);
                QStringList shifted;
                for (const QString& d :
                     fields.value(QStringLiteral("exdates")).toStringList())
                    shifted.append(QDate::fromString(d, Qt::ISODate)
                                       .addDays(delta).toString(Qt::ISODate));
                fields[QStringLiteral("exdates")] = shifted;
                for (QVariant& v : m_events) {
                    QVariantMap o = v.toMap();
                    if (o.value(QStringLiteral("recurrenceId")).toString() != id)
                        continue;
                    o[QStringLiteral("originalDate")] =
                        QDate::fromString(
                            o.value(QStringLiteral("originalDate")).toString(),
                            Qt::ISODate).addDays(delta).toString(Qt::ISODate);
                    v = o;
                }
            }
            applyFields(m, true);
            m_events[i] = m;
            persist();
            return m_error.isEmpty();
        }
        if (scope == QStringLiteral("occurrence")) {
            // Edit one occurrence: an override replaces it; the
            // series rule itself is untouched.
            for (QVariant& v : m_events) {
                QVariantMap o = v.toMap();
                if (o.value(QStringLiteral("recurrenceId")).toString() == id
                    && o.value(QStringLiteral("originalDate")).toString()
                           == occurrenceDate) {
                    applyFields(o, false);
                    o[QStringLiteral("rrule")] = QString();
                    o[QStringLiteral("exdates")] = QStringList();
                    v = o;
                    persist();
                    return m_error.isEmpty();
                }
            }
            QVariantMap o = m;
            o[QStringLiteral("id")] = newId();
            o[QStringLiteral("recurrenceId")] = id;
            o[QStringLiteral("originalDate")] = occurrenceDate;
            o[QStringLiteral("created")] = now;
            applyFields(o, false);
            o[QStringLiteral("rrule")] = QString();
            o[QStringLiteral("exdates")] = QStringList();
            m_events << o;
            persist();
            return m_error.isEmpty();
        }
        if (scope == QStringLiteral("following") && occ > masterDate) {
            // Split: truncate the old series the day before, start a
            // new series with the edited fields at the occurrence.
            RRule oldRule; QString parseError;
            parseRRule(m.value(QStringLiteral("rrule")).toString(),
                       oldRule, parseError);
            // Remaining COUNT for the new series when the rule was
            // not itself edited in this save.
            QString newRrule = fields.value(QStringLiteral("rrule")).toString();
            if (oldRule.count >= 0
                && newRrule == m.value(QStringLiteral("rrule")).toString()) {
                const QList<QDate> before = expandDates(
                    masterDate,
                    QTime::fromString(m.value(QStringLiteral("time")).toString(),
                                      QStringLiteral("HH:mm")),
                    oldRule, masterDate, occ.addDays(-1));
                RRule adjusted = oldRule;
                adjusted.count = qMax(1, oldRule.count - int(before.size()));
                newRrule = canonicalRRule(adjusted);
            }
            oldRule.count = -1;
            oldRule.until = occ.addDays(-1);
            oldRule.untilTime = QTime();
            m[QStringLiteral("rrule")] = canonicalRRule(oldRule);
            m[QStringLiteral("updated")] = now;
            markDirty(m);
            m_events[i] = m;
            // Overrides at/after the split belong to the old series
            // no longer; the new series starts clean.
            for (int j = m_events.size() - 1; j >= 0; --j) {
                const QVariantMap o = m_events[j].toMap();
                if (o.value(QStringLiteral("recurrenceId")).toString() == id
                    && o.value(QStringLiteral("originalDate")).toString()
                           >= occurrenceDate)
                    m_events.removeAt(j);
            }
            QVariantMap fresh;
            applyFields(fresh, true);
            fresh[QStringLiteral("rrule")] = newRrule;
            QStringList keptExdates;
            for (const QString& d :
                 fields.value(QStringLiteral("exdates")).toStringList())
                if (d >= occurrenceDate) keptExdates.append(d);
            fresh[QStringLiteral("exdates")] = keptExdates;
            fresh[QStringLiteral("id")] = newId();
            fresh[QStringLiteral("recurrenceId")] = QString();
            fresh[QStringLiteral("originalDate")] = QString();
            fresh[QStringLiteral("created")] = now;
            // The split-off series is a new server resource (new UID,
            // no href yet) in the same calendar; attendees/organizer
            // carry over from the old master.
            fresh[QStringLiteral("calendarHref")] =
                m.value(QStringLiteral("calendarHref"));
            fresh[QStringLiteral("calendarName")] =
                m.value(QStringLiteral("calendarName"));
            fresh[QStringLiteral("uid")] =
                m.value(QStringLiteral("calendarHref")).toString().isEmpty()
                    ? QString() : newId();
            fresh[QStringLiteral("organizer")] =
                m.value(QStringLiteral("organizer"));
            fresh[QStringLiteral("organizerName")] =
                m.value(QStringLiteral("organizerName"));
            fresh[QStringLiteral("attendees")] =
                m.value(QStringLiteral("attendees"));
            markDirty(fresh);
            m_events << normalize(fresh);
            persist();
            return m_error.isEmpty();
        }
        // "following" from the first occurrence == whole series.
        applyFields(m, true);
        m_events[i] = m;
        persist();
        return m_error.isEmpty();
    }
    m_error = QStringLiteral("That event no longer exists."); emit changed();
    return false;
}
bool CalendarBackend::updateEvent(const QString& id, const QString& title,
                                  const QString& date, const QString& time,
                                  const QString& endTime, const QString& location,
                                  const QString& notes, const QString& color) {
    // Preserve any existing recurrence, multi-day span, alert and
    // time zone: the legacy signature has none of them to give, so
    // it must not silently strip them. A moved start keeps the
    // same span. Its date/time are LOCAL wall time, so a zoned
    // event's fields are converted into its zone first (the
    // updateEventEx fields are wall time in tzid).
    if (!calendarsMasterOn()) {
        m_error = kCalendarsOffNote; emit changed(); return false;
    }
    ensureLoaded();
    QString rrule; QStringList exdates; QString endDate; QString tzid;
    int alertMinutes = -1; int spanDays = 0;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            rrule = m.value(QStringLiteral("rrule")).toString();
            exdates = m.value(QStringLiteral("exdates")).toStringList();
            tzid = m.value(QStringLiteral("tzid")).toString();
            alertMinutes =
                m.value(QStringLiteral("alertMinutes"), -1).toInt();
            spanDays = spanExtraDays(m);
            const QDate newStart = QDate::fromString(date, Qt::ISODate);
            if (spanDays > 0 && newStart.isValid())
                endDate = newStart.addDays(spanDays).toString(Qt::ISODate);
            break;
        }
    }
    QString wallDate = date, wallTime = time, wallEnd = endTime,
            wallEndDate = endDate;
    if (!tzid.isEmpty() && !time.trimmed().isEmpty()
            && ICal::resolveTimeZone(tzid).isValid()) {
        const QVariantMap start = convertWallTime(date, time,
                                                  QString(), tzid);
        if (!start.value(QStringLiteral("ok")).toBool()) {
            m_error = start.value(QStringLiteral("error")).toString();
            emit changed(); return false;
        }
        wallDate = start.value(QStringLiteral("date")).toString();
        wallTime = start.value(QStringLiteral("time")).toString();
        if (!endTime.trimmed().isEmpty()) {
            const QVariantMap end = convertWallTime(
                endDate.isEmpty() ? date : endDate, endTime,
                QString(), tzid);
            if (!end.value(QStringLiteral("ok")).toBool()) {
                m_error = end.value(QStringLiteral("error")).toString();
                emit changed(); return false;
            }
            wallEnd = end.value(QStringLiteral("time")).toString();
            const QString endWallDate =
                end.value(QStringLiteral("date")).toString();
            wallEndDate = endWallDate > wallDate ? endWallDate
                                                 : QString();
        } else if (spanDays > 0) {
            // No end time given: keep the span in wall days.
            wallEndDate = QDate::fromString(wallDate, Qt::ISODate)
                              .addDays(spanDays).toString(Qt::ISODate);
        } else {
            wallEndDate = QString();
        }
    }
    return updateEventEx(id, title, wallDate, wallTime, wallEnd,
                         location, notes, color, rrule, exdates,
                         QStringLiteral("series"), QString(),
                         wallEndDate, alertMinutes, tzid);
}
void CalendarBackend::removeEventEx(const QString& id, const QString& scope,
                                    const QString& occurrenceDate) {
    if (!calendarsMasterOn()) {
        m_error = kCalendarsOffNote; emit changed(); return;
    }
    ensureLoaded();
    const QDate occ = QDate::fromString(occurrenceDate, Qt::ISODate);
    for (int i = 0; i < m_events.size(); ++i) {
        QVariantMap m = m_events[i].toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        const bool isOverride =
            !m.value(QStringLiteral("recurrenceId")).toString().isEmpty();
        const bool recurring =
            !m.value(QStringLiteral("rrule")).toString().isEmpty();
        if (isOverride) {
            // Deleting an edited occurrence deletes that occurrence:
            // drop the override and EXDATE the original date so the
            // master does not resurrect it.
            const QString masterId =
                m.value(QStringLiteral("recurrenceId")).toString();
            const QString original =
                m.value(QStringLiteral("originalDate")).toString();
            m_events.removeAt(i);
            for (QVariant& v : m_events) {
                QVariantMap master = v.toMap();
                if (master.value(QStringLiteral("id")).toString() != masterId)
                    continue;
                QStringList ex =
                    master.value(QStringLiteral("exdates")).toStringList();
                if (!ex.contains(original)) ex.append(original);
                std::sort(ex.begin(), ex.end());
                master[QStringLiteral("exdates")] = ex;
                markDirty(master);
                v = master;
                break;
            }
            persist();
            return;
        }
        if (recurring && scope == QStringLiteral("occurrence") && occ.isValid()) {
            QStringList ex = m.value(QStringLiteral("exdates")).toStringList();
            if (!ex.contains(occurrenceDate)) ex.append(occurrenceDate);
            std::sort(ex.begin(), ex.end());
            m[QStringLiteral("exdates")] = ex;
            markDirty(m);
            m_events[i] = m;
            // An override for the same date goes too.
            for (int j = m_events.size() - 1; j >= 0; --j) {
                const QVariantMap o = m_events[j].toMap();
                if (o.value(QStringLiteral("recurrenceId")).toString() == id
                    && o.value(QStringLiteral("originalDate")).toString()
                           == occurrenceDate)
                    m_events.removeAt(j);
            }
            persist();
            return;
        }
        const QDate masterDate = QDate::fromString(
            m.value(QStringLiteral("date")).toString(), Qt::ISODate);
        if (recurring && scope == QStringLiteral("following")
            && occ.isValid() && occ > masterDate) {
            RRule rule; QString parseError;
            parseRRule(m.value(QStringLiteral("rrule")).toString(),
                       rule, parseError);
            rule.count = -1;
            rule.until = occ.addDays(-1);
            rule.untilTime = QTime();
            m[QStringLiteral("rrule")] = canonicalRRule(rule);
            markDirty(m);
            m_events[i] = m;
            for (int j = m_events.size() - 1; j >= 0; --j) {
                const QVariantMap o = m_events[j].toMap();
                if (o.value(QStringLiteral("recurrenceId")).toString() == id
                    && o.value(QStringLiteral("originalDate")).toString()
                           >= occurrenceDate)
                    m_events.removeAt(j);
            }
            persist();
            return;
        }
        // Whole series (or plain event): master + its overrides.
        // A synced resource leaves a tombstone so the DELETE pushes
        // on next sync (If-Match guarded); local-only just vanishes.
        if (!m.value(QStringLiteral("href")).toString().isEmpty()) {
            m_tombstones << QVariantMap{
                {QStringLiteral("href"), m.value(QStringLiteral("href"))},
                {QStringLiteral("etag"), m.value(QStringLiteral("etag"))},
                {QStringLiteral("calendarHref"),
                 m.value(QStringLiteral("calendarHref"))},
                {QStringLiteral("uid"), m.value(QStringLiteral("uid"))},
                {QStringLiteral("title"), m.value(QStringLiteral("title"))}};
            if (!saveSyncState())
                m_syncError = QStringLiteral(
                    "The deletion could not be recorded in "
                    "caldav.json; the event may reappear after a "
                    "restart until it syncs.");
        }
        for (int j = m_events.size() - 1; j >= 0; --j) {
            const QVariantMap o = m_events[j].toMap();
            if (o.value(QStringLiteral("id")).toString() == id
                || o.value(QStringLiteral("recurrenceId")).toString() == id)
                m_events.removeAt(j);
        }
        persist();
        return;
    }
    persist();
}
void CalendarBackend::removeEvent(const QString& id) {
    removeEventEx(id, QStringLiteral("series"), QString());
}

// ---- CalDAV account, sync, invitations -----------------------------
// Pull: PROPFIND Depth:1 (etag listing = deletion detection) +
// REPORT calendar-query (VEVENT time-range −370d…+1095d, VTODO
// unbounded). Push: DELETE tombstones, then PUT dirty resources,
// both If-Match guarded; a 412 or a changed remote etag under local
// edits becomes a named conflict, never a silent overwrite.
namespace {
QString passwordFilePath() { return dataFile(QStringLiteral("caldav-password.txt")); }
QString normHref(const QString& href) {
    QUrl url(QUrl::fromPercentEncoding(href.toUtf8()));
    QString path = url.path();
    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    // Scheme/host compare case-insensitively (a server echoing
    // "EXAMPLE.com" must not make every local copy look deleted);
    // the path stays case-sensitive, as DAV paths are.
    return url.scheme().toLower() + QStringLiteral("://")
        + url.host().toLower()
        + (url.port() >= 0 ? QLatin1Char(':') + QString::number(url.port())
                           : QString())
        + path;
}
QString nearestColorKey(const QString& hex, int fallbackIndex) {
    static const QList<QPair<QString, QString>> palette{
        {QStringLiteral("blue"), QStringLiteral("#0a84ff")},
        {QStringLiteral("violet"), QStringLiteral("#bf5af2")},
        {QStringLiteral("green"), QStringLiteral("#30d158")},
        {QStringLiteral("orange"), QStringLiteral("#ff9f0a")},
        {QStringLiteral("red"), QStringLiteral("#ff453a")},
        {QStringLiteral("teal"), QStringLiteral("#64d2ff")}};
    if (hex.size() == 7) {
        auto rgb = [](const QString& h, int& r, int& g, int& b) {
            r = h.mid(1, 2).toInt(nullptr, 16);
            g = h.mid(3, 2).toInt(nullptr, 16);
            b = h.mid(5, 2).toInt(nullptr, 16);
        };
        int r, g, b; rgb(hex, r, g, b);
        QString best; int bestDist = 1 << 30;
        for (const auto& entry : palette) {
            int pr, pg, pb; rgb(entry.second, pr, pg, pb);
            const int d = (r - pr) * (r - pr) + (g - pg) * (g - pg)
                        + (b - pb) * (b - pb);
            if (d < bestDist) { bestDist = d; best = entry.first; }
        }
        return best;
    }
    return palette[qAbs(fallbackIndex) % palette.size()].first;
}
// One modelled VALARM: ACTION:DISPLAY with a relative TRIGGER at
// or before the start (-PT15M, -P1D, PT0S), whole minutes, no
// REPEAT. Returns minutes-before-start, or -1 when the block is
// not modelled (audio/email action, absolute or end-related
// trigger, sub-minute offset, repeats) — those ride through
// verbatim in rawSubcomponents instead of being approximated.
int parseValarmMinutes(const QString& block) {
    QString action, trigger, related;
    bool repeat = false;
    for (const QString& line : block.split(QStringLiteral("\r\n"))) {
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0) continue;
        const QStringList head = line.left(colon).split(QLatin1Char(';'));
        const QString name = head.first().trimmed().toUpper();
        const QString value = line.mid(colon + 1).trimmed();
        if (name == QStringLiteral("ACTION")) action = value.toUpper();
        else if (name == QStringLiteral("REPEAT")) repeat = true;
        else if (name == QStringLiteral("TRIGGER")) {
            trigger = value.toUpper();
            for (int i = 1; i < head.size(); ++i) {
                const int eq = head[i].indexOf(QLatin1Char('='));
                if (eq > 0 && head[i].left(eq).trimmed().toUpper()
                                  == QStringLiteral("RELATED"))
                    related = head[i].mid(eq + 1).trimmed().toUpper();
            }
        }
    }
    if (action != QStringLiteral("DISPLAY") || repeat
        || (!related.isEmpty() && related != QStringLiteral("START")))
        return -1;
    static const QRegularExpression dur(
        QStringLiteral("^(-)?P(?:(\\d+)W)?(?:(\\d+)D)?"
                       "(?:T(?:(\\d+)H)?(?:(\\d+)M)?(?:(\\d+)S)?)?$"));
    const auto match = dur.match(trigger);
    if (!match.hasMatch()) return -1;
    const qint64 seconds = match.captured(2).toLongLong() * 7 * 86400
        + match.captured(3).toLongLong() * 86400
        + match.captured(4).toLongLong() * 3600
        + match.captured(5).toLongLong() * 60
        + match.captured(6).toLongLong();
    // A positive trigger fires after the start: not an alert offset
    // this app models. Sub-minute and >4-week offsets likewise.
    if (seconds % 60 != 0) return -1;
    if (match.captured(1).isEmpty() && seconds != 0) return -1;
    const qint64 minutes = seconds / 60;
    return minutes <= 40320 ? int(minutes) : -1;
}
QString valarmBlock(int alertMinutes, const QString& title) {
    QString trigger;
    if (alertMinutes == 0) trigger = QStringLiteral("PT0S");
    else if (alertMinutes % 1440 == 0)
        trigger = QStringLiteral("-P%1D").arg(alertMinutes / 1440);
    else if (alertMinutes % 60 == 0)
        trigger = QStringLiteral("-PT%1H").arg(alertMinutes / 60);
    else
        trigger = QStringLiteral("-PT%1M").arg(alertMinutes);
    return QStringList{QStringLiteral("BEGIN:VALARM"),
                       QStringLiteral("ACTION:DISPLAY"),
                       QStringLiteral("TRIGGER:") + trigger,
                       QStringLiteral("DESCRIPTION:")
                           + ICal::escapeText(title),
                       QStringLiteral("END:VALARM")}
        .join(QStringLiteral("\r\n"));
}
const QSet<QString>& managedProps() {
    static const QSet<QString> managed{
        QStringLiteral("UID"), QStringLiteral("DTSTAMP"),
        QStringLiteral("DTSTART"), QStringLiteral("DTEND"),
        QStringLiteral("DUE"), QStringLiteral("DURATION"),
        QStringLiteral("SUMMARY"), QStringLiteral("LOCATION"),
        QStringLiteral("DESCRIPTION"), QStringLiteral("RRULE"),
        QStringLiteral("EXDATE"), QStringLiteral("RECURRENCE-ID"),
        QStringLiteral("ORGANIZER"), QStringLiteral("ATTENDEE"),
        QStringLiteral("STATUS"), QStringLiteral("SEQUENCE"),
        QStringLiteral("PERCENT-COMPLETE"), QStringLiteral("PRIORITY")};
    return managed;
}
// One iCalendar component -> local event map. Returns empty map for
// a component with no usable date (counted as skipped by the caller).
QVariantMap componentToMap(const ICal::Component& comp,
                           const QString& selfEmail) {
    QVariantMap m;
    const bool todo = comp.type == QStringLiteral("VTODO");
    m[QStringLiteral("kind")] = todo ? QStringLiteral("todo")
                                     : QStringLiteral("event");
    m[QStringLiteral("uid")] = comp.value(QStringLiteral("UID"));
    // Security batch791: SUMMARY/LOCATION/DESCRIPTION and the
    // ORGANIZER CN below are remote-chosen verbatim text. Every
    // QML Text sink showing them (month/all-day/timeline pills,
    // search hits, invitation cards, conflict cards) must stay
    // textFormat: Text.PlainText, never AutoText -- a title
    // carrying <img src="http://127.0.0.1:8080/x.png"> would
    // otherwise be parsed as markup and fetched on display.
    m[QStringLiteral("title")] = ICal::unescapeText(
        comp.value(QStringLiteral("SUMMARY")));
    if (m.value(QStringLiteral("title")).toString().isEmpty())
        m[QStringLiteral("title")] = QStringLiteral("(no title)");
    m[QStringLiteral("location")] = ICal::unescapeText(
        comp.value(QStringLiteral("LOCATION")));
    m[QStringLiteral("notes")] = ICal::unescapeText(
        comp.value(QStringLiteral("DESCRIPTION")));
    m[QStringLiteral("status")] =
        comp.value(QStringLiteral("STATUS")).toUpper();
    m[QStringLiteral("sequence")] =
        comp.value(QStringLiteral("SEQUENCE")).toInt();
    m[QStringLiteral("percentComplete")] =
        comp.value(QStringLiteral("PERCENT-COMPLETE")).toInt();
    m[QStringLiteral("priority")] =
        comp.value(QStringLiteral("PRIORITY")).toInt();
    m[QStringLiteral("rrule")] = comp.value(QStringLiteral("RRULE"));

    const ICal::Property* startProp = comp.first(QStringLiteral("DTSTART"));
    const ICal::Property* dueProp = comp.first(QStringLiteral("DUE"));
    ICal::DateTimeValue start;
    if (startProp) start = ICal::parseDateTime(*startProp);
    if (todo && dueProp) {
        // A to-do is shown on its due date (falling back to DTSTART).
        const ICal::DateTimeValue due = ICal::parseDateTime(*dueProp);
        if (due.valid) start = due;
    }
    if (!start.valid) return {};
    m[QStringLiteral("date")] = start.date.toString(Qt::ISODate);
    m[QStringLiteral("time")] = start.isDate
        ? QString() : start.time.toString(QStringLiteral("HH:mm"));
    m[QStringLiteral("tzid")] = start.tzid;
    m[QStringLiteral("endDate")] = QString();
    m[QStringLiteral("endTime")] = QString();
    if (const ICal::Property* endProp = comp.first(QStringLiteral("DTEND"))) {
        const ICal::DateTimeValue end = ICal::parseDateTime(*endProp);
        if (end.valid && start.isDate) {
            // All-day DTEND is exclusive.
            const QDate last = end.date.addDays(-1);
            if (last > start.date)
                m[QStringLiteral("endDate")] = last.toString(Qt::ISODate);
        } else if (end.valid) {
            if (end.date > start.date)
                m[QStringLiteral("endDate")] = end.date.toString(Qt::ISODate);
            m[QStringLiteral("endTime")] =
                end.time.toString(QStringLiteral("HH:mm"));
        }
    }
    if (m.value(QStringLiteral("endTime")).toString().isEmpty()
        && !start.isDate) {
        // DURATION (PnDTnHnMnS subset) or a one-hour default.
        int seconds = 3600;
        static const QRegularExpression dur(
            QStringLiteral("^P(?:(\\d+)W)?(?:(\\d+)D)?"
                           "(?:T(?:(\\d+)H)?(?:(\\d+)M)?(?:(\\d+)S)?)?$"));
        const auto match = dur.match(comp.value(QStringLiteral("DURATION")));
        if (match.hasMatch()) {
            seconds = match.captured(1).toInt() * 7 * 86400
                    + match.captured(2).toInt() * 86400
                    + match.captured(3).toInt() * 3600
                    + match.captured(4).toInt() * 60
                    + match.captured(5).toInt();
            if (seconds <= 0) seconds = 3600;
        }
        const QDateTime endDt = QDateTime(start.date, start.time)
                                    .addSecs(seconds);
        if (endDt.date() > start.date)
            m[QStringLiteral("endDate")] = endDt.date().toString(Qt::ISODate);
        m[QStringLiteral("endTime")] =
            endDt.time().toString(QStringLiteral("HH:mm"));
    }
    QStringList exdates;
    for (const ICal::Property* ex : comp.all(QStringLiteral("EXDATE"))) {
        for (const QString& one : ex->value.split(QLatin1Char(','))) {
            ICal::Property single = *ex;
            single.value = one.trimmed();
            const ICal::DateTimeValue v = ICal::parseDateTime(single);
            if (v.valid) exdates << v.date.toString(Qt::ISODate);
        }
    }
    std::sort(exdates.begin(), exdates.end());
    exdates.removeDuplicates();
    m[QStringLiteral("exdates")] = exdates;
    if (const ICal::Property* rid = comp.first(QStringLiteral("RECURRENCE-ID"))) {
        const ICal::DateTimeValue v = ICal::parseDateTime(*rid);
        if (v.valid)
            m[QStringLiteral("originalDate")] = v.date.toString(Qt::ISODate);
    }
    if (const ICal::Property* org = comp.first(QStringLiteral("ORGANIZER"))) {
        m[QStringLiteral("organizer")] = ICal::calAddressEmail(org->value);
        m[QStringLiteral("organizerName")] =
            org->params.value(QStringLiteral("CN"));
    }
    QVariantList attendees;
    QString selfPartstat;
    for (const ICal::Property* att : comp.all(QStringLiteral("ATTENDEE"))) {
        const QString email = ICal::calAddressEmail(att->value);
        QVariantMap a{
            {QStringLiteral("email"), email},
            {QStringLiteral("name"), att->params.value(QStringLiteral("CN"))},
            {QStringLiteral("partstat"),
             att->params.value(QStringLiteral("PARTSTAT")).toUpper()},
            {QStringLiteral("role"),
             att->params.value(QStringLiteral("ROLE")).toUpper()},
            {QStringLiteral("rsvp"),
             att->params.value(QStringLiteral("RSVP")).toUpper()
                 == QStringLiteral("TRUE")}};
        attendees << a;
        if (!selfEmail.isEmpty() && email == selfEmail)
            selfPartstat = a.value(QStringLiteral("partstat")).toString();
    }
    m[QStringLiteral("attendees")] = attendees;
    m[QStringLiteral("selfPartstat")] = selfPartstat;
    // Everything we do not model rides along verbatim.
    QStringList extra;
    for (const ICal::Property& p : comp.props) {
        if (managedProps().contains(p.name)) continue;
        QString line = p.name;
        for (auto it = p.params.constBegin(); it != p.params.constEnd(); ++it) {
            // Backend batch1148 (extra1148): quote param values
            // holding ':'/';'/',' exactly as ICal::propertyLine
            // does. splitLine stripped the quotes on parse, so
            // rebuilding unquoted (ALTREP=cid:p1@x, CN=Doe; Jo)
            // made mapToComponent split inside the value and
            // corrupt the property on re-export/sync.
            QString v = it.value();
            if (v.contains(QLatin1Char(':'))
                || v.contains(QLatin1Char(';'))
                || v.contains(QLatin1Char(',')))
                v = QLatin1Char('"') + v + QLatin1Char('"');
            line += QLatin1Char(';') + it.key() + QLatin1Char('=') + v;
        }
        extra << line + QLatin1Char(':') + p.value;
    }
    m[QStringLiteral("extraProps")] = extra;
    // The first modelled VALARM becomes alertMinutes (and leaves
    // the raw list, so re-serializing regenerates exactly one);
    // every other subcomponent rides through verbatim.
    int alertMinutes = -1;
    QStringList raw;
    for (const QString& block : comp.rawSubcomponents) {
        if (alertMinutes < 0
            && block.startsWith(QStringLiteral("BEGIN:VALARM"))) {
            const int parsed = parseValarmMinutes(block);
            if (parsed >= 0) { alertMinutes = parsed; continue; }
        }
        raw << block;
    }
    m[QStringLiteral("alertMinutes")] = alertMinutes;
    m[QStringLiteral("rawSubcomponents")] = raw;
    return m;
}

// Local event map -> iCalendar component (inverse of the above).
ICal::Component mapToComponent(const QVariantMap& m) {
    ICal::Component comp;
    const bool todo = m.value(QStringLiteral("kind")).toString()
                      == QStringLiteral("todo");
    comp.type = todo ? QStringLiteral("VTODO") : QStringLiteral("VEVENT");
    auto add = [&comp](const QString& name, const QString& value,
                       const QMap<QString, QString>& params = {}) {
        comp.props.append(ICal::Property{name, params, value});
    };
    add(QStringLiteral("UID"), m.value(QStringLiteral("uid")).toString());
    add(QStringLiteral("DTSTAMP"),
        QDateTime::currentDateTimeUtc().toString(
            QStringLiteral("yyyyMMdd'T'HHmmss'Z'")));
    const QDate date = QDate::fromString(
        m.value(QStringLiteral("date")).toString(), Qt::ISODate);
    const QTime time = QTime::fromString(
        m.value(QStringLiteral("time")).toString(), QStringLiteral("HH:mm"));
    const QString tzid = m.value(QStringLiteral("tzid")).toString();
    comp.props.append(ICal::makeDateTime(QStringLiteral("DTSTART"),
                                         date, time, tzid));
    const QDate endDate = QDate::fromString(
        m.value(QStringLiteral("endDate")).toString(), Qt::ISODate);
    const QTime endTime = QTime::fromString(
        m.value(QStringLiteral("endTime")).toString(), QStringLiteral("HH:mm"));
    if (todo) {
        comp.props.append(ICal::makeDateTime(
            QStringLiteral("DUE"), endDate.isValid() ? endDate : date,
            endTime, tzid));
        if (m.value(QStringLiteral("percentComplete")).toInt() > 0)
            add(QStringLiteral("PERCENT-COMPLETE"),
                QString::number(m.value(QStringLiteral("percentComplete")).toInt()));
        if (m.value(QStringLiteral("priority")).toInt() > 0)
            add(QStringLiteral("PRIORITY"),
                QString::number(m.value(QStringLiteral("priority")).toInt()));
    } else if (!time.isValid()) {
        const QDate last = endDate.isValid() ? endDate : date;
        comp.props.append(ICal::makeDateTime(QStringLiteral("DTEND"),
                                             last.addDays(1), QTime(), QString()));
    } else {
        comp.props.append(ICal::makeDateTime(
            QStringLiteral("DTEND"), endDate.isValid() ? endDate : date,
            endTime.isValid() ? endTime : time.addSecs(3600), tzid));
    }
    add(QStringLiteral("SUMMARY"),
        ICal::escapeText(m.value(QStringLiteral("title")).toString()));
    if (!m.value(QStringLiteral("location")).toString().isEmpty())
        add(QStringLiteral("LOCATION"),
            ICal::escapeText(m.value(QStringLiteral("location")).toString()));
    if (!m.value(QStringLiteral("notes")).toString().isEmpty())
        add(QStringLiteral("DESCRIPTION"),
            ICal::escapeText(m.value(QStringLiteral("notes")).toString()));
    if (!m.value(QStringLiteral("rrule")).toString().isEmpty())
        add(QStringLiteral("RRULE"), m.value(QStringLiteral("rrule")).toString());
    const QStringList exdates =
        m.value(QStringLiteral("exdates")).toStringList();
    if (!exdates.isEmpty()) {
        QStringList values;
        QMap<QString, QString> params;
        for (const QString& d : exdates) {
            const QDate exDate = QDate::fromString(d, Qt::ISODate);
            const ICal::Property p = ICal::makeDateTime(
                QStringLiteral("EXDATE"), exDate, time, tzid);
            values << p.value;
            params = p.params;
        }
        add(QStringLiteral("EXDATE"), values.join(QLatin1Char(',')), params);
    }
    const QString original =
        m.value(QStringLiteral("originalDate")).toString();
    if (!original.isEmpty()
        && !m.value(QStringLiteral("recurrenceId")).toString().isEmpty())
        comp.props.append(ICal::makeDateTime(
            QStringLiteral("RECURRENCE-ID"),
            QDate::fromString(original, Qt::ISODate), time, tzid));
    const QString organizer =
        m.value(QStringLiteral("organizer")).toString();
    if (!organizer.isEmpty()) {
        QMap<QString, QString> params;
        const QString cn = m.value(QStringLiteral("organizerName")).toString();
        if (!cn.isEmpty()) params[QStringLiteral("CN")] = cn;
        add(QStringLiteral("ORGANIZER"),
            QStringLiteral("mailto:") + organizer, params);
    }
    for (const QVariant& v : m.value(QStringLiteral("attendees")).toList()) {
        const QVariantMap a = v.toMap();
        QMap<QString, QString> params;
        if (!a.value(QStringLiteral("name")).toString().isEmpty())
            params[QStringLiteral("CN")] = a.value(QStringLiteral("name")).toString();
        if (!a.value(QStringLiteral("partstat")).toString().isEmpty())
            params[QStringLiteral("PARTSTAT")] =
                a.value(QStringLiteral("partstat")).toString();
        if (!a.value(QStringLiteral("role")).toString().isEmpty())
            params[QStringLiteral("ROLE")] = a.value(QStringLiteral("role")).toString();
        if (a.value(QStringLiteral("rsvp")).toBool())
            params[QStringLiteral("RSVP")] = QStringLiteral("TRUE");
        add(QStringLiteral("ATTENDEE"),
            QStringLiteral("mailto:") + a.value(QStringLiteral("email")).toString(),
            params);
    }
    if (!m.value(QStringLiteral("status")).toString().isEmpty())
        add(QStringLiteral("STATUS"), m.value(QStringLiteral("status")).toString());
    add(QStringLiteral("SEQUENCE"),
        QString::number(m.value(QStringLiteral("sequence")).toInt()));
    for (const QString& line :
         m.value(QStringLiteral("extraProps")).toStringList()) {
        // Verbatim "NAME;PARAMS:value" — split at the first colon
        // outside quotes (params we stored never contain raw colons
        // outside quotes; values may).
        bool inQuotes = false;
        int colon = -1;
        for (int i = 0; i < line.size(); ++i) {
            if (line[i] == QLatin1Char('"')) inQuotes = !inQuotes;
            else if (line[i] == QLatin1Char(':') && !inQuotes) { colon = i; break; }
        }
        if (colon <= 0) continue;
        // Backend batch1148 (extra1148): split the head on ';'
        // outside quotes and strip the quotes again, mirroring
        // ICal::splitLine -- a quoted CN="Doe; Jo" is one param,
        // and keeping its quotes would make propertyLine wrap
        // it a second time.
        QStringList head;
        QString cur;
        bool headQuotes = false;
        for (const QChar c : line.left(colon)) {
            if (c == QLatin1Char('"')) { headQuotes = !headQuotes; cur += c; }
            else if (c == QLatin1Char(';') && !headQuotes) {
                head << cur; cur.clear();
            } else cur += c;
        }
        head << cur;
        ICal::Property p;
        p.name = head.first().toUpper();
        if (managedProps().contains(p.name)) continue;
        for (int i = 1; i < head.size(); ++i) {
            const int eq = head[i].indexOf(QLatin1Char('='));
            if (eq > 0) {
                QString v = head[i].mid(eq + 1).trimmed();
                if (v.size() >= 2 && v.startsWith(QLatin1Char('"'))
                    && v.endsWith(QLatin1Char('"')))
                    v = v.mid(1, v.size() - 2);
                p.params[head[i].left(eq).trimmed().toUpper()] = v;
            }
        }
        p.value = line.mid(colon + 1);
        comp.props.append(p);
    }
    comp.rawSubcomponents =
        m.value(QStringLiteral("rawSubcomponents")).toStringList();
    const int alertMinutes =
        m.value(QStringLiteral("alertMinutes"), -1).toInt();
    if (alertMinutes >= 0 && alertMinutes <= 40320)
        comp.rawSubcomponents << valarmBlock(
            alertMinutes, m.value(QStringLiteral("title")).toString());
    return comp;
}
} // namespace

bool CalendarBackend::accountConfigured() const {
    return !accountServer().isEmpty() && !accountUser().isEmpty();
}
QString CalendarBackend::accountServer() const {
    if (!calendarsMasterOn() || !ensureLoaded()) return QString();
    return m_account.value(QStringLiteral("server")).toString();
}
QString CalendarBackend::accountUser() const {
    if (!calendarsMasterOn() || !ensureLoaded()) return QString();
    return m_account.value(QStringLiteral("user")).toString();
}
QString CalendarBackend::accountEmail() const {
    if (!calendarsMasterOn() || !ensureLoaded()) return QString();
    return m_account.value(QStringLiteral("email")).toString();
}
QString CalendarBackend::selfEmail() const {
    QString email = accountEmail().trimmed().toLower();
    if (email.isEmpty() && accountUser().contains(QLatin1Char('@')))
        email = accountUser().trimmed().toLower();
    return email;
}
QString CalendarBackend::defaultCalendarHref() const {
    if (!calendarsMasterOn() || !ensureLoaded()) return QString();
    const QString wanted =
        m_account.value(QStringLiteral("defaultCalendarHref")).toString();
    for (const QVariant& c : m_calendars) {
        const QVariantMap cal = c.toMap();
        if (cal.value(QStringLiteral("href")).toString() == wanted)
            return wanted;
    }
    for (const QVariant& c : m_calendars) {
        const QVariantMap cal = c.toMap();
        const QStringList comps =
            cal.value(QStringLiteral("components")).toStringList();
        if (comps.isEmpty() || comps.contains(QStringLiteral("VEVENT")))
            return cal.value(QStringLiteral("href")).toString();
    }
    return QString();
}
QVariantList CalendarBackend::invitations() const {
    if (!calendarsMasterOn() || !ensureLoaded()) return {};
    const QString self = selfEmail();
    QVariantList out;
    if (self.isEmpty()) return out;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("kind")).toString() != QStringLiteral("event"))
            continue;
        if (!m.value(QStringLiteral("recurrenceId")).toString().isEmpty())
            continue; // invitations are per series master
        const QString organizer =
            m.value(QStringLiteral("organizer")).toString();
        if (organizer.isEmpty() || organizer == self) continue;
        bool invited = false;
        for (const QVariant& a : m.value(QStringLiteral("attendees")).toList())
            if (a.toMap().value(QStringLiteral("email")).toString() == self)
                invited = true;
        if (invited) out << m;
    }
    std::sort(out.begin(), out.end(), eventLess);
    return out;
}
QVariantList CalendarBackend::conflicts() const {
    if (!calendarsMasterOn() || !ensureLoaded()) return {};
    QVariantList out;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("conflict")).toBool()
            && m.value(QStringLiteral("recurrenceId")).toString().isEmpty())
            out << m;
    }
    return out;
}

// ---- iCalendar file export / import --------------------------------
// Same component conversion as CalDAV, so a file round-trip keeps
// recurrence, exceptions, overrides and unmodelled data. The local
// calendar colour rides in X-VISION-COLOR (other apps ignore it).
namespace {
QString expandUserPath(const QString& path) {
    QString t = path.trimmed();
    if (t.startsWith(QStringLiteral("file://")))
        t = QUrl(t).toLocalFile();
    if (t.startsWith(QStringLiteral("~/")))
        t = QDir::homePath() + t.mid(1);
    return t;
}
} // namespace

QVariant CalendarBackend::exportIcs(const QString& path) {
    auto fail = [](const QString& why) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("path"), QString()},
                           {QStringLiteral("count"), 0},
                           {QStringLiteral("error"), why}};
    };
    if (!calendarsMasterOn()) return fail(kCalendarsOffNote);
    ensureLoaded();
    QString dest = expandUserPath(path);
    if (dest.isEmpty())
        dest = QDir::homePath()
               + QStringLiteral("/Documents/Vision-Calendar.ics");
    if (!dest.toLower().endsWith(QStringLiteral(".ics")))
        dest += QStringLiteral(".ics");
    dest = QDir::cleanPath(QFileInfo(dest).absoluteFilePath());
    if (!QDir().mkpath(QFileInfo(dest).absolutePath()))
        return fail(QStringLiteral("Could not create folder %1.")
                        .arg(QFileInfo(dest).absolutePath()));

    ICal::Calendar cal;
    cal.prodId = QStringLiteral("-//Vision OS//Calendar//EN");
    QSet<QString> seenTimezones;
    for (const QVariant& v : m_events) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("uid")).toString().isEmpty())
            m[QStringLiteral("uid")] =
                m.value(QStringLiteral("id")).toString()
                + QStringLiteral("@vision-os.local");
        ICal::Component comp = mapToComponent(m);
        const QString color = m.value(QStringLiteral("color")).toString();
        if (colors().contains(color))
            comp.props.append(ICal::Property{
                QStringLiteral("X-VISION-COLOR"), {}, color});
        cal.components.append(comp);
        for (const QString& tz :
             m.value(QStringLiteral("rawTimezones")).toStringList())
            if (!seenTimezones.contains(tz)) {
                seenTimezones.insert(tz);
                cal.rawTimezones << tz;
            }
    }
    const QByteArray bytes = ICal::serialize(cal).toUtf8();

    // Never overwrite: "name.ics", then "name 2.ics", …
    const QString stem = dest.left(dest.size() - 4);
    for (int n = 1; n < 1000; ++n) {
        const QString candidate = n == 1
            ? dest
            : stem + QStringLiteral(" %1.ics").arg(n);
        QFile f(candidate);
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            // batch321 icslink: a dangling symlink occupies its
            // name but exists() follows it and reads free, so a
            // planted link at the export name (default
            // Vision-Calendar.ics) failed the export outright
            // instead of taking the next name. NewOnly already
            // refuses to write through it; skip it like any
            // other taken name, target never created.
            const QFileInfo taken(candidate);
            if (taken.exists() || taken.isSymLink()) continue;
            return fail(QStringLiteral("Could not write %1: %2")
                            .arg(candidate, f.errorString()));
        }
        if (f.write(bytes) != bytes.size() || !f.flush()) {
            const QString why = f.errorString();
            f.close();
            QFile::remove(candidate); // no partial export left behind
            return fail(QStringLiteral("Could not write %1: %2")
                            .arg(candidate, why));
        }
        return QVariantMap{{QStringLiteral("ok"), true},
                {QStringLiteral("path"), candidate},
                {QStringLiteral("count"), int(cal.components.size())},
                {QStringLiteral("error"), QString()}};
    }
    return fail(QStringLiteral("Too many exports named like %1 — "
                               "move some aside first.").arg(dest));
}

QVariant CalendarBackend::importIcs(const QString& path) {
    auto fail = [](const QString& why) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("added"), 0},
                           {QStringLiteral("duplicates"), 0},
                           {QStringLiteral("skipped"), 0},
                           {QStringLiteral("error"), why}};
    };
    if (!calendarsMasterOn()) return fail(kCalendarsOffNote);
    ensureLoaded();
    const QString src = expandUserPath(path);
    // Security batch120: a shared/downloaded .ics is untrusted.
    // readAll() with no regular-file or size check OOMs on a huge
    // file and never returns on a path symlinked to /dev/zero.
    // Regular files only, 16 MB cap (text-editor parity, far above
    // any real single-calendar export), bounded read(cap+1) so a
    // file growing after the size check cannot run away.
    constexpr qint64 kMaxIcsBytes = 16LL * 1024 * 1024;
    const QFileInfo fi(src);
    if (fi.exists() && !fi.isFile())
        return fail(QStringLiteral("%1 is not a regular file and "
                                   "was not imported.")
                        .arg(QFileInfo(src).fileName()));
    if (fi.size() > kMaxIcsBytes)
        return fail(QStringLiteral("%1 is over the 16 MB limit and "
                                   "was not imported.")
                        .arg(QFileInfo(src).fileName()));
    QFile f(src);
    if (!f.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("Could not read %1: %2")
                        .arg(src, f.errorString()));
    const QByteArray bytes = f.read(kMaxIcsBytes + 1);
    if (bytes.size() > kMaxIcsBytes)
        return fail(QStringLiteral("%1 is over the 16 MB limit and "
                                   "was not imported.")
                        .arg(QFileInfo(src).fileName()));
    ICal::Calendar cal;
    QString parseError;
    int skipped = 0;
    if (!ICal::parse(QString::fromUtf8(bytes), cal, parseError,
                     &skipped))
        return fail(QStringLiteral("%1 is not an iCalendar file: %2")
                        .arg(QFileInfo(src).fileName(), parseError));

    // Existing UID + occurrence keys, for duplicate detection, and
    // UID -> local master id so imported overrides attach to the
    // right series (theirs in the file, or one already here).
    QSet<QString> known;
    QHash<QString, QString> masterByUid;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        const QString uid = m.value(QStringLiteral("uid")).toString();
        if (uid.isEmpty()) continue;
        known.insert(uid + QLatin1Char('|')
                     + m.value(QStringLiteral("originalDate")).toString());
        if (m.value(QStringLiteral("recurrenceId")).toString().isEmpty())
            masterByUid.insert(uid, m.value(QStringLiteral("id")).toString());
    }

    int added = 0, duplicates = 0;
    // Masters first, then overrides, whatever order the file used.
    QList<ICal::Component> ordered = cal.components;
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const ICal::Component& a, const ICal::Component& b) {
        return !a.first(QStringLiteral("RECURRENCE-ID"))
               && b.first(QStringLiteral("RECURRENCE-ID"));
    });
    for (const ICal::Component& comp : ordered) {
        QVariantMap m = componentToMap(comp, selfEmail());
        if (m.isEmpty()) { ++skipped; continue; } // no usable date
        const QString uid = m.value(QStringLiteral("uid")).toString();
        const QString original =
            m.value(QStringLiteral("originalDate")).toString();
        if (!uid.isEmpty()
            && known.contains(uid + QLatin1Char('|') + original)) {
            ++duplicates;
            continue;
        }
        const QString rrule = m.value(QStringLiteral("rrule")).toString();
        if (!rrule.isEmpty()
            && !validateRecurrence(
                    rrule, m.value(QStringLiteral("date")).toString())
                    .isEmpty()) {
            ++skipped; // a rule we cannot expand honestly
            continue;
        }
        // Local colour, when the file carries ours.
        QStringList extra =
            m.value(QStringLiteral("extraProps")).toStringList();
        for (int i = extra.size() - 1; i >= 0; --i) {
            if (extra.at(i).startsWith(
                    QStringLiteral("X-VISION-COLOR:"))) {
                const QString color = extra.at(i).mid(15).trimmed();
                if (colors().contains(color))
                    m[QStringLiteral("color")] = color;
                extra.removeAt(i);
            }
        }
        m[QStringLiteral("extraProps")] = extra;
        // Imported copies are local: no server resource, no push.
        for (const char* key : {"href", "etag", "calendarHref",
                                "calendarName", "conflictKind",
                                "conflictEtag"})
            m[QLatin1String(key)] = QString();
        m[QStringLiteral("dirty")] = false;
        m[QStringLiteral("conflict")] = false;
        m[QStringLiteral("forcePush")] = false;
        m[QStringLiteral("rawTimezones")] = cal.rawTimezones;
        m[QStringLiteral("id")] = newId();
        m[QStringLiteral("created")] =
            QDateTime::currentDateTime().toString(Qt::ISODate);
        m[QStringLiteral("updated")] = m[QStringLiteral("created")];
        if (!original.isEmpty()) {
            const QString masterId = masterByUid.value(uid);
            if (masterId.isEmpty()) {
                // Override whose series is neither in the file nor
                // here: keep it as the standalone event it is.
                m[QStringLiteral("originalDate")] = QString();
                m[QStringLiteral("recurrenceId")] = QString();
            } else {
                m[QStringLiteral("recurrenceId")] = masterId;
            }
        } else if (!uid.isEmpty()) {
            masterByUid.insert(uid, m.value(QStringLiteral("id")).toString());
        }
        if (!uid.isEmpty())
            known.insert(uid + QLatin1Char('|')
                         + m.value(QStringLiteral("originalDate")).toString());
        m_events << normalize(m);
        ++added;
    }
    if (added > 0) persist();
    return QVariantMap{{QStringLiteral("ok"), true},
            {QStringLiteral("added"), added},
            {QStringLiteral("duplicates"), duplicates},
            {QStringLiteral("skipped"), skipped},
            {QStringLiteral("error"), QString()}};
}

void CalendarBackend::loadSyncState() const {
    const QString path = dataFile(QStringLiteral("caldav.json"));
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray raw = f.readAll();
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
        if (doc.isObject()) {
            const QVariantMap root = doc.object().toVariantMap();
            m_account = root.value(QStringLiteral("account")).toMap();
            m_calendars = root.value(QStringLiteral("calendars")).toList();
            m_tombstones = root.value(QStringLiteral("tombstones")).toList();
            m_lastSync = root.value(QStringLiteral("lastSync")).toString();
        } else if (!raw.trimmed().isEmpty()) {
            // Never let a later save silently destroy a corrupt-but-
            // recoverable account file (same rule as events.json).
            const QString backup = path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(
                      QStringLiteral("yyyyMMdd-HHmmss"));
            QFile::rename(path, backup);
            m_syncError = QStringLiteral(
                "The saved account file was unreadable and was moved "
                "to %1; connect the account again.").arg(backup);
        }
    }
    // The password is never persisted in plaintext. An older build
    // kept a 0600 password file: read it into memory for this
    // session, then delete it, whatever the build flavour.
    bool migrated = false;
    if (QFile::exists(passwordFilePath())) {
        QFile legacy(passwordFilePath());
        if (legacy.open(QIODevice::ReadOnly))
            m_sessionPassword =
                QString::fromUtf8(legacy.readAll()).trimmed();
        legacy.close();
        migrated = !m_sessionPassword.isEmpty();
        if (!QFile::remove(passwordFilePath()))
            m_syncError = QStringLiteral(
                "Could not delete the old plaintext password file at "
                "%1 — delete it manually.").arg(passwordFilePath());
    }
    // Label where the password will come from, honestly.
#ifdef GLASS_HAVE_QTKEYCHAIN
    m_passwordSource = migrated
        ? QStringLiteral("this session only (migrated from the old "
                         "plaintext file, now deleted — reconnect to "
                         "store it in the system keychain)")
        : QStringLiteral("system keychain (QtKeychain)");
#else
    if (migrated)
        m_passwordSource = QStringLiteral(
            "this session only (migrated from the old plaintext file, "
            "now deleted; QtKeychain is not available in this build, "
            "so it is never written to disk — you will type it again "
            "next launch)");
    else if (!qEnvironmentVariableIsEmpty("GLASS_CALDAV_PASSWORD"))
        m_passwordSource = QStringLiteral(
            "environment variable GLASS_CALDAV_PASSWORD");
    else
        m_passwordSource = QStringLiteral(
            "this session only — QtKeychain is not available in this "
            "build, so the password is never written to disk and you "
            "will type it again next launch");
#endif
    if (accountConfigured() && m_lastSync.isEmpty())
        m_syncStatus = QStringLiteral("Account configured — not synced yet.");
    else if (!m_lastSync.isEmpty())
        m_syncStatus = QStringLiteral("Last synced %1.").arg(m_lastSync);
}
bool CalendarBackend::saveSyncState() {
    const QVariantMap root{
        {QStringLiteral("account"), m_account},
        {QStringLiteral("calendars"), m_calendars},
        {QStringLiteral("tombstones"), m_tombstones},
        {QStringLiteral("lastSync"), m_lastSync}};
    // Security batch1035: caldav.json carries the account
    // server/user/email and calendar hrefs -- same owner-only
    // 0600 + symlink-drop discipline as saveList above.
    const QString path = dataFile(QStringLiteral("caldav.json"));
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonObject::fromVariantMap(root)).toJson();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
    return true;
}

void CalendarBackend::resolvePassword(
    std::function<void(const QString&, const QString&)> cb) {
    // An explicitly typed (or migrated) session password wins: it
    // is the newest thing the user told us.
    if (!m_sessionPassword.isEmpty()) { cb(m_sessionPassword, QString()); return; }
#ifdef GLASS_HAVE_QTKEYCHAIN
    auto* job = new QKeychain::ReadPasswordJob(
        QStringLiteral("Glass Calendar CalDAV"), this);
    job->setKey(accountUser() + QLatin1Char('@') + accountServer());
    connect(job, &QKeychain::Job::finished, this,
            [this, job, cb](QKeychain::Job*) {
        if (job->error() == QKeychain::NoError
            && !job->textData().isEmpty()) {
            m_passwordSource = QStringLiteral("system keychain (QtKeychain)");
            cb(job->textData(), QString());
            return;
        }
        const QString env = qEnvironmentVariable("GLASS_CALDAV_PASSWORD");
        if (!env.isEmpty()) {
            m_passwordSource = QStringLiteral(
                "environment variable GLASS_CALDAV_PASSWORD");
            cb(env, QString());
            return;
        }
        if (job->error() != QKeychain::NoError
            && job->error() != QKeychain::EntryNotFound) {
            // Locked keychain / no backend is not "no password":
            // say which, so the user fixes the right thing.
            cb(QString(), QStringLiteral(
                   "The system keychain could not be read (%1). "
                   "Unlock it, or open Calendar Accounts and type "
                   "the password again.").arg(job->errorString()));
            return;
        }
        cb(QString(), QString());
    });
    job->start();
#else
    const QString env = qEnvironmentVariable("GLASS_CALDAV_PASSWORD");
    if (!env.isEmpty()) {
        m_passwordSource = QStringLiteral(
            "environment variable GLASS_CALDAV_PASSWORD");
        cb(env, QString());
        return;
    }
    cb(QString(), QString());
#endif
}

void CalendarBackend::storePassword(
    const QString& password, std::function<void(bool, const QString&)> cb) {
    // Always keep it for this session first, so a keychain failure
    // degrades to session-only instead of blocking the sync.
    m_sessionPassword = password;
    QFile::remove(passwordFilePath()); // legacy plaintext, if any
#ifdef GLASS_HAVE_QTKEYCHAIN
    auto* job = new QKeychain::WritePasswordJob(
        QStringLiteral("Glass Calendar CalDAV"), this);
    job->setKey(accountUser() + QLatin1Char('@') + accountServer());
    job->setTextData(password);
    connect(job, &QKeychain::Job::finished, this,
            [this, job, cb](QKeychain::Job*) {
        if (job->error() == QKeychain::NoError) {
            m_passwordSource = QStringLiteral("system keychain (QtKeychain)");
            cb(true, QString());
        } else {
            m_passwordSource = QStringLiteral(
                "this session only — storing in the system keychain "
                "failed (%1), so it was not written anywhere")
                                  .arg(job->errorString());
            cb(true, QStringLiteral(
                   "Could not store the password in the system "
                   "keychain (%1); it is kept for this session only.")
                         .arg(job->errorString()));
        }
    });
    job->start();
#else
    m_passwordSource = QStringLiteral(
        "this session only — QtKeychain is not available in this "
        "build, so the password is never written to disk and you "
        "will type it again next launch");
    cb(true, QString());
#endif
}

namespace {
bool isLoopbackHost(const QString& host) {
    const QString h = host.toLower();
    return h == QStringLiteral("localhost")
        || h == QStringLiteral("::1")
        || h.startsWith(QStringLiteral("127."));
}
} // namespace

bool CalendarBackend::connectAccount(const QString& server,
                                     const QString& user,
                                     const QString& email,
                                     const QString& password) {
    if (!calendarsMasterOn()) {
        m_syncError = kCalendarsOffNote; emit changed(); return false;
    }
    ensureLoaded();
    QString url = server.trimmed();
    if (!url.contains(QStringLiteral("://")))
        url = QStringLiteral("https://") + url;
    QUrl parsed(url);
    if (!parsed.isValid() || parsed.host().isEmpty()
        || (parsed.scheme() != QStringLiteral("https")
            && parsed.scheme() != QStringLiteral("http"))) {
        m_syncError = QStringLiteral(
            "That server address is not a valid http(s) URL.");
        emit changed();
        return false;
    }
    if (!parsed.userName().isEmpty() || !parsed.password().isEmpty()) {
        // A pasted https://user:password@host would otherwise be
        // persisted verbatim in caldav.json — plaintext at rest.
        m_syncError = QStringLiteral(
            "Remove the username/password from the server address "
            "and enter them in the fields below instead.");
        emit changed();
        return false;
    }
    if (parsed.scheme() == QStringLiteral("http")
        && !isLoopbackHost(parsed.host())) {
        // Basic/Digest over plain http sends the password (and every
        // event) unencrypted. Loopback (a local Radicale) is fine.
        m_syncError = QStringLiteral(
            "That address uses plain http, which would send your "
            "password and events unencrypted. Use the https address "
            "(http is only accepted for a server on this device).");
        emit changed();
        return false;
    }
    if (user.trimmed().isEmpty()) {
        m_syncError = QStringLiteral("Enter the account username.");
        emit changed();
        return false;
    }
    parsed.setQuery(QString());
    parsed.setFragment(QString());
    url = parsed.toString();
    while (url.size() > 1 && url.endsWith(QLatin1Char('/'))
           && parsed.path() == QStringLiteral("/"))
        url.chop(1);
    const bool identityChanged = accountConfigured()
        && (accountServer() != url
            || accountUser() != user.trimmed());
    if (identityChanged) {
        // Events/tombstones belong to the old account: detach them
        // (local copies stay) so they are never pushed to, or
        // deleted from, a server under new credentials.
        detachSynced();
        m_sessionPassword.clear();
        m_caldav.clearCredentials();
        persist(); // detached state must survive a restart too
    }
    ++m_syncGeneration; // any in-flight run is now stale
    const QVariantMap previousAccount = m_account;
    m_account[QStringLiteral("server")] = url;
    m_account[QStringLiteral("user")] = user.trimmed();
    m_account[QStringLiteral("email")] = email.trimmed().toLower();
    if (!saveSyncState()) {
        m_account = previousAccount;
        m_syncError = QStringLiteral(
            "Could not write caldav.json in the app data folder; "
            "the account was not saved.");
        emit changed();
        return false;
    }
    emit changed();
    if (!password.isEmpty()) {
        storePassword(password, [this](bool ok, const QString& error) {
            if (!ok) {
                m_syncError = error;
                emit changed();
                return;
            }
            startSync();
            if (!error.isEmpty()) {
                // Keychain-store warning (session-only fallback):
                // keep it visible; passwordSource carries it too.
                m_syncError = error;
                emit changed();
            }
        });
    } else {
        startSync();
    }
    return true;
}

void CalendarBackend::detachSynced() {
    m_calendars.clear();
    m_tombstones.clear();
    m_lastSync.clear();
    m_account.remove(QStringLiteral("defaultCalendarHref"));
    for (QVariant& v : m_events) {
        QVariantMap m = v.toMap();
        for (const char* key : {"href", "etag", "calendarHref",
                                "calendarName", "conflictKind",
                                "conflictEtag"})
            m[QLatin1String(key)] = QString();
        m[QStringLiteral("dirty")] = false;
        m[QStringLiteral("conflict")] = false;
        m[QStringLiteral("forcePush")] = false;
        v = m;
    }
}

void CalendarBackend::removeAccount() {
    if (!calendarsMasterOn()) {
        m_syncError = kCalendarsOffNote; emit changed(); return;
    }
    ensureLoaded();
#ifdef GLASS_HAVE_QTKEYCHAIN
    const QString keychainKey = accountUser() + QLatin1Char('@')
                              + accountServer();
    const bool hadAccount = accountConfigured();
#endif
    ++m_syncGeneration; // in-flight sync callbacks become no-ops
    m_syncQueued = false;
    m_syncing = false;
    m_sessionPassword.clear();
    m_caldav.clearCredentials();
    detachSynced();
    m_account.clear();
    m_syncStatus = QStringLiteral(
        "Account removed. Synced events remain as local copies.");
    m_syncError.clear();
    QFile::remove(passwordFilePath()); // legacy plaintext, if any
#ifdef GLASS_HAVE_QTKEYCHAIN
    if (hadAccount) {
        auto* job = new QKeychain::DeletePasswordJob(
            QStringLiteral("Glass Calendar CalDAV"), this);
        job->setKey(keychainKey);
        const int generation = m_syncGeneration;
        connect(job, &QKeychain::Job::finished, this,
                [this, job, generation](QKeychain::Job*) {
            if (generation != m_syncGeneration) return; // reconnected
            if (job->error() != QKeychain::NoError
                && job->error() != QKeychain::EntryNotFound) {
                m_syncError = QStringLiteral(
                    "The account was removed here, but its password "
                    "could not be deleted from the system keychain "
                    "(%1).").arg(job->errorString());
                emit changed();
            }
        });
        job->start();
    }
#endif
    if (!saveSyncState())
        m_syncError = QStringLiteral(
            "Could not write caldav.json in the app data folder; "
            "the removed account may reappear next launch.");
    persist();
}

void CalendarBackend::setDefaultCalendar(const QString& href) {
    if (!calendarsMasterOn()) {
        m_syncError = kCalendarsOffNote; emit changed(); return;
    }
    ensureLoaded();
    m_account[QStringLiteral("defaultCalendarHref")] = href;
    if (!saveSyncState())
        m_syncError = QStringLiteral(
            "Could not write caldav.json in the app data folder.");
    emit changed();
}

void CalendarBackend::syncNow() {
    if (!calendarsMasterOn()) {
        m_syncError = kCalendarsOffNote; emit changed(); return;
    }
    ensureLoaded();
    startSync();
}

bool CalendarBackend::respondToInvitation(const QString& eventId,
                                          const QString& response) {
    if (!calendarsMasterOn()) {
        m_syncError = kCalendarsOffNote; emit changed(); return false;
    }
    ensureLoaded();
    const QString partstat =
        response == QStringLiteral("accepted") ? QStringLiteral("ACCEPTED")
        : response == QStringLiteral("declined") ? QStringLiteral("DECLINED")
        : response == QStringLiteral("tentative") ? QStringLiteral("TENTATIVE")
        : QString();
    if (partstat.isEmpty()) return false;
    const QString self = selfEmail();
    for (QVariant& v : m_events) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != eventId) continue;
        if (m.value(QStringLiteral("conflict")).toBool()) {
            m_syncError = QStringLiteral(
                "This event has a sync conflict; resolve it in "
                "Calendar Accounts before replying, so the reply is "
                "not written over the server's newer copy.");
            emit changed();
            return false;
        }
        QVariantList attendees = m.value(QStringLiteral("attendees")).toList();
        bool found = false;
        for (QVariant& a : attendees) {
            QVariantMap att = a.toMap();
            if (att.value(QStringLiteral("email")).toString() == self) {
                att[QStringLiteral("partstat")] = partstat;
                a = att;
                found = true;
            }
        }
        if (!found) {
            m_syncError = QStringLiteral(
                "Your address (%1) is not an attendee of this event, "
                "so there is nothing to reply as.").arg(self);
            emit changed();
            return false;
        }
        m[QStringLiteral("attendees")] = attendees;
        m[QStringLiteral("selfPartstat")] = partstat;
        markDirty(m);
        v = m;
        persist();
        // Push now; if offline the PARTSTAT stays dirty and the
        // status line says the reply has not reached the server.
        startSync();
        return true;
    }
    return false;
}

void CalendarBackend::resolveConflict(const QString& eventId, bool keepLocal) {
    if (!calendarsMasterOn()) {
        m_syncError = kCalendarsOffNote; emit changed(); return;
    }
    ensureLoaded();
    for (int i = 0; i < m_events.size(); ++i) {
        QVariantMap m = m_events[i].toMap();
        if (m.value(QStringLiteral("id")).toString() != eventId) continue;
        if (!m.value(QStringLiteral("conflict")).toBool()) return;
        const QString kind = m.value(QStringLiteral("conflictKind")).toString();
        if (keepLocal) {
            if (kind == QStringLiteral("deleted")) {
                m[QStringLiteral("href")] = QString(); // recreate
                m[QStringLiteral("etag")] = QString();
                m[QStringLiteral("forcePush")] = false;
            } else {
                // Push over the server's newer copy, guarded by its
                // current etag so a third change still 412s. Only
                // when no etag could be learned does the user's
                // explicit Keep Mine authorise an unguarded PUT.
                m[QStringLiteral("etag")] =
                    m.value(QStringLiteral("conflictEtag"));
                m[QStringLiteral("forcePush")] =
                    m.value(QStringLiteral("conflictEtag"))
                        .toString().isEmpty();
            }
            m[QStringLiteral("dirty")] = true;
            m[QStringLiteral("conflict")] = false;
            m[QStringLiteral("conflictKind")] = QString();
            m[QStringLiteral("conflictEtag")] = QString();
            m_events[i] = m;
        } else if (kind == QStringLiteral("deleted")) {
            const QString id = eventId;
            for (int j = m_events.size() - 1; j >= 0; --j) {
                const QVariantMap o = m_events[j].toMap();
                if (o.value(QStringLiteral("id")).toString() == id
                    || o.value(QStringLiteral("recurrenceId")).toString() == id)
                    m_events.removeAt(j);
            }
        } else {
            m[QStringLiteral("dirty")] = false;
            m[QStringLiteral("conflict")] = false;
            m[QStringLiteral("forcePush")] = false;
            m[QStringLiteral("conflictKind")] = QString();
            m[QStringLiteral("conflictEtag")] = QString();
            m[QStringLiteral("etag")] = QString(); // force re-pull
            // Overrides may be locally edited too; drop them so the
            // server copy replaces the whole resource cleanly.
            for (int j = m_events.size() - 1; j >= 0; --j)
                if (m_events[j].toMap()
                        .value(QStringLiteral("recurrenceId")).toString()
                    == eventId)
                    m_events.removeAt(j);
            for (QVariant& v : m_events)
                if (v.toMap().value(QStringLiteral("id")).toString() == eventId)
                    v = m;
        }
        persist();
        startSync();
        return;
    }
}

namespace {
// Shared state for one sync run (sequential callback chain).
struct SyncRun {
    int pulled = 0, pushed = 0, deleted = 0, skipped = 0, conflictCount = 0;
    int retries = 0;
    QString firstError;
    bool offline = false;
    // Auth failure or offline (after transport retries): stop the
    // chain instead of hammering every remaining calendar/item
    // with credentials the server already refused, or timing out
    // once per item while offline.
    bool abort = false;
    bool authFailed = false;
    void noteError(const QString& error, bool isOffline = false) {
        if (firstError.isEmpty() && !error.isEmpty()) firstError = error;
        offline = offline || isOffline;
    }
    void noteResponse(const CalDavClient::Response& r) {
        retries += qMax(0, r.attempts - 1);
        if (r.authFailed || r.offline) abort = true;
        authFailed = authFailed || r.authFailed;
        if (!r.error.isEmpty()) noteError(r.error, r.offline);
    }
};
} // namespace

void CalendarBackend::syncRunStale(int generation) {
    if (m_activeSyncGeneration != generation) return; // newer run owns it
    m_syncing = false;
    if (m_syncQueued) {
        m_syncQueued = false;
        startSync(); // for the account that replaced this run
    }
}

void CalendarBackend::startSync() {
    if (!calendarsMasterOn()) return; // batch940
    if (m_syncing) {
        // Not dropped: rerun once the current run finishes (an
        // edit/RSVP/connect during a sync must still reach the
        // server, and the status must not claim it already did).
        m_syncQueued = true;
        return;
    }
    if (!accountConfigured()) {
        m_syncError = QStringLiteral(
            "No calendar account is configured yet.");
        emit changed();
        return;
    }
    m_syncing = true;
    m_syncError.clear();
    m_syncStatus = QStringLiteral("Syncing…");
    const int generation = m_syncGeneration;
    m_activeSyncGeneration = generation;
    emit changed();
    resolvePassword([this, generation](const QString& password,
                                       const QString& pwError) {
        if (generation != m_syncGeneration) {
            syncRunStale(generation);
            return;
        }
        if (password.isEmpty()) {
            m_syncing = false;
            m_syncQueued = false; // rerunning cannot invent a password
            m_syncError = pwError.isEmpty()
                ? QStringLiteral(
                      "No password is stored for this account. Open "
                      "Calendar Accounts and enter it (source: %1).")
                      .arg(m_passwordSource)
                : pwError;
            m_syncStatus = QStringLiteral("Not synced.");
            emit changed();
            return;
        }
        m_caldav.setCredentials(accountUser(), password);
        m_caldav.discover(QUrl(accountServer()),
                          [this, generation](
                              const CalDavClient::Discovery& d) {
            if (generation != m_syncGeneration) {
                syncRunStale(generation);
                return;
            }
            auto run = std::make_shared<SyncRun>();
            if (!d.ok) {
                m_syncing = false;
                m_syncError = d.error;
                m_syncStatus = d.offline
                    ? QStringLiteral("Offline — local events unchanged.")
                    : d.authFailed
                        ? QStringLiteral("Sign-in refused — local "
                                         "events unchanged.")
                        : QStringLiteral("Sync failed.");
                emit changed();
                if (m_syncQueued && !d.offline && !d.authFailed) {
                    m_syncQueued = false;
                    startSync();
                } else {
                    m_syncQueued = false;
                }
                return;
            }
            // Refresh the calendar list from discovery.
            QVariantList calendars;
            for (const auto& cal : d.calendars) {
                calendars << QVariantMap{
                    {QStringLiteral("href"), cal.href},
                    {QStringLiteral("name"),
                     cal.displayName.isEmpty()
                         ? QUrl(cal.href).path().section(
                               QLatin1Char('/'), -2, -2)
                         : cal.displayName},
                    {QStringLiteral("color"), cal.calendarColor},
                    {QStringLiteral("components"), cal.components}};
            }
            m_calendars = calendars;
            saveSyncState();
            emit changed();

            // Sequential chain: pull each calendar, then push.
            auto pullNext = std::make_shared<std::function<void(int)>>();
            auto pushAll = std::make_shared<std::function<void()>>();
            auto finish = [this, run, generation]() {
                if (generation != m_syncGeneration) {
                    syncRunStale(generation);
                    return;
                }
                m_syncing = false;
                const QString now = QDateTime::currentDateTime().toString(
                    QStringLiteral("d MMM yyyy, HH:mm"));
                // lastSync means "fully synced": conflicts, skipped
                // server items or errors must not advance it.
                const bool clean = run->firstError.isEmpty()
                    && run->conflictCount == 0 && run->skipped == 0;
                if (clean) {
                    m_lastSync = now;
                    m_syncError.clear();
                    m_syncStatus = QStringLiteral(
                        "Synced %1 · %2 pulled, %3 pushed%4%5.")
                        .arg(now).arg(run->pulled).arg(run->pushed)
                        .arg(run->deleted
                                 ? QStringLiteral(", %1 deleted").arg(run->deleted)
                                 : QString())
                        .arg(run->retries
                                 ? QStringLiteral(" (after %1 retr%2)")
                                       .arg(run->retries)
                                       .arg(run->retries == 1
                                                ? QStringLiteral("y")
                                                : QStringLiteral("ies"))
                                 : QString());
                } else if (run->firstError.isEmpty()) {
                    m_syncError.clear();
                    m_syncStatus = QStringLiteral(
                        "Sync finished %1 · %2 pulled, %3 pushed — "
                        "not fully synced%4.")
                        .arg(now).arg(run->pulled).arg(run->pushed)
                        .arg(run->skipped
                                 ? QStringLiteral(" · %1 server item(s) "
                                                  "skipped (no usable "
                                                  "date)")
                                       .arg(run->skipped)
                                 : QString());
                } else {
                    m_syncError = run->firstError;
                    m_syncStatus = run->offline
                        ? QStringLiteral("Offline — changes stay on this "
                                         "device until the next sync.")
                        : run->authFailed
                            ? QStringLiteral("Sign-in refused — changes "
                                             "stay on this device.")
                            : QStringLiteral("Sync finished with errors.");
                }
                if (run->conflictCount > 0)
                    m_syncStatus += QStringLiteral(
                        " %1 conflict(s) need your decision in Calendar "
                        "Accounts.").arg(run->conflictCount);
                if (!saveSyncState() && m_syncError.isEmpty())
                    m_syncError = QStringLiteral(
                        "Could not write caldav.json in the app data "
                        "folder; sync state may not survive a restart.");
                persist(); // also emits changed()
                if (m_syncQueued) {
                    m_syncQueued = false;
                    // Rerun for edits/connects that landed mid-run,
                    // unless the server just refused us or we are
                    // offline — then the dirty flags + status above
                    // already say the truth, and hammering helps no
                    // one.
                    if (!run->abort) startSync();
                }
            };

            *pushAll = [this, run, finish, generation]() {
                // Tombstones first, then dirty resources, one at a
                // time so etag updates land before the next request.
                // Each item is attempted once per run: a failure is
                // noted, the item stays queued/dirty for next sync,
                // and the chain moves on (never loops, never hangs).
                auto triedTombstones = std::make_shared<QSet<QString>>();
                auto triedDirty = std::make_shared<QSet<QString>>();
                auto step = std::make_shared<std::function<void()>>();
                *step = [this, run, finish, step, triedTombstones,
                         triedDirty, generation]() {
                    if (generation != m_syncGeneration) {
                        syncRunStale(generation);
                        return;
                    }
                    if (run->abort) { finish(); return; }
                    for (const QVariant& tv : m_tombstones) {
                        const QVariantMap tomb = tv.toMap();
                        const QString href =
                            tomb.value(QStringLiteral("href")).toString();
                        if (triedTombstones->contains(href)) continue;
                        triedTombstones->insert(href);
                        const QString etag =
                            tomb.value(QStringLiteral("etag")).toString();
                        if (etag.isEmpty()) {
                            // No known etag: an unguarded DELETE could
                            // remove a copy someone else edited after
                            // the local delete. Stay queued, say so;
                            // the pull listing normally fills the
                            // etag in before we get here.
                            run->noteError(QStringLiteral(
                                "A deleted event (%1) has no known "
                                "server version tag, so it was not "
                                "deleted on the server; it stays "
                                "queued rather than risk deleting a "
                                "newer copy.")
                                .arg(tomb.value(QStringLiteral("title"))
                                         .toString()));
                            continue;
                        }
                        QMap<QByteArray, QByteArray> headers;
                        headers["If-Match"] =
                            ('"' + etag + '"').toLatin1();
                        m_caldav.request(
                            "DELETE", QUrl(href), {}, {}, -1, headers,
                            [this, run, step, href, generation](
                                const CalDavClient::Response& r) {
                                if (generation != m_syncGeneration) {
                                    syncRunStale(generation);
                                    return;
                                }
                                run->retries += qMax(0, r.attempts - 1);
                                if (r.status == 404 || r.error.isEmpty()) {
                                    for (int i = m_tombstones.size() - 1;
                                         i >= 0; --i)
                                        if (m_tombstones[i].toMap()
                                                .value(QStringLiteral("href"))
                                                .toString() == href)
                                            m_tombstones.removeAt(i);
                                    if (r.status != 404) ++run->deleted;
                                } else if (r.status == 412) {
                                    // Changed on the server after the
                                    // local delete: drop the tombstone
                                    // so the server copy reappears on
                                    // the next pull instead of being
                                    // silently deleted later.
                                    for (int i = m_tombstones.size() - 1;
                                         i >= 0; --i)
                                        if (m_tombstones[i].toMap()
                                                .value(QStringLiteral("href"))
                                                .toString() == href)
                                            m_tombstones.removeAt(i);
                                    run->noteError(QStringLiteral(
                                        "A deleted event changed on "
                                        "the server, so it was not "
                                        "deleted there; the server "
                                        "copy will reappear on the "
                                        "next sync."));
                                } else {
                                    run->noteResponse(r);
                                }
                                saveSyncState();
                                (*step)();
                            });
                        return;
                    }
                    // Dirty resources (master or any override dirty;
                    // overrides ride with their master).
                    int idx = -1;
                    for (int i = 0; i < m_events.size(); ++i) {
                        const QVariantMap m = m_events[i].toMap();
                        if (!m.value(QStringLiteral("conflict")).toBool()
                            && !triedDirty->contains(
                                   m.value(QStringLiteral("id")).toString())
                            && m.value(QStringLiteral("recurrenceId"))
                                   .toString().isEmpty()
                            && !m.value(QStringLiteral("calendarHref"))
                                    .toString().isEmpty()
                            && groupDirty(m_events, m)) {
                            idx = i;
                            break;
                        }
                    }
                    if (idx < 0) { finish(); return; }
                    QVariantMap master = m_events[idx].toMap();
                    const QString masterId =
                        master.value(QStringLiteral("id")).toString();
                    triedDirty->insert(masterId);
                    if (master.value(QStringLiteral("uid")).toString().isEmpty()) {
                        master[QStringLiteral("uid")] = newId();
                        // Write it back now: otherwise the next pull
                        // cannot match this resource by UID and
                        // inserts a duplicate.
                        m_events[idx] = master;
                    }
                    const QString href =
                        master.value(QStringLiteral("href")).toString();
                    const QString knownEtag =
                        master.value(QStringLiteral("etag")).toString();
                    if (!href.isEmpty() && knownEtag.isEmpty()
                        && !master.value(QStringLiteral("forcePush"))
                                .toBool()) {
                        // Existing resource, unknown server version:
                        // an unguarded PUT could silently overwrite
                        // someone else's edit. Learn the current
                        // etag and surface a conflict for the user
                        // to decide (Keep Mine then pushes guarded
                        // by that etag).
                        m_caldav.fetchEtag(
                            QUrl(href),
                            [this, run, step, masterId, generation](
                                const CalDavClient::Response& r) {
                                if (generation != m_syncGeneration) {
                                    syncRunStale(generation);
                                    return;
                                }
                                run->retries += qMax(0, r.attempts - 1);
                                if (r.authFailed || r.offline) {
                                    run->noteResponse(r);
                                    (*step)();
                                    return;
                                }
                                for (QVariant& v : m_events) {
                                    QVariantMap m = v.toMap();
                                    if (m.value(QStringLiteral("id"))
                                            .toString() != masterId)
                                        continue;
                                    m[QStringLiteral("conflict")] = true;
                                    m[QStringLiteral("conflictKind")] =
                                        r.status == 404
                                            ? QStringLiteral("deleted")
                                            : QStringLiteral("modified");
                                    m[QStringLiteral("conflictEtag")] =
                                        r.etag;
                                    v = m;
                                }
                                ++run->conflictCount;
                                (*step)();
                            });
                        return;
                    }
                    // SEQUENCE bumps on every pushed revision so
                    // other clients/organizers see a newer copy.
                    const int sentSequence =
                        master.value(QStringLiteral("sequence")).toInt() + 1;
                    master[QStringLiteral("sequence")] = sentSequence;
                    ICal::Calendar cal;
                    cal.rawTimezones =
                        master.value(QStringLiteral("rawTimezones")).toStringList();
                    cal.components << mapToComponent(master);
                    for (const QVariant& v : m_events) {
                        const QVariantMap o = v.toMap();
                        if (o.value(QStringLiteral("recurrenceId")).toString()
                            == masterId)
                            cal.components << mapToComponent(o);
                    }
                    const QString sentFingerprint =
                        resourceFingerprint(m_events, masterId);
                    QString putHref = href;
                    QMap<QByteArray, QByteArray> headers;
                    if (putHref.isEmpty()) {
                        QString base =
                            master.value(QStringLiteral("calendarHref")).toString();
                        if (!base.endsWith(QLatin1Char('/')))
                            base += QLatin1Char('/');
                        putHref = base + QString::fromLatin1(QUrl::toPercentEncoding(
                                          master.value(QStringLiteral("uid"))
                                              .toString()))
                             + QStringLiteral(".ics");
                        headers["If-None-Match"] = "*";
                    } else if (!knownEtag.isEmpty()) {
                        headers["If-Match"] =
                            ('"' + knownEtag + '"').toLatin1();
                    }
                    // else: forcePush — the user explicitly chose
                    // Keep Mine with no learnable etag.
                    m_caldav.request(
                        "PUT", QUrl(putHref),
                        ICal::serialize(cal).toUtf8(),
                        "text/calendar; charset=utf-8", -1, headers,
                        [this, run, step, masterId, putHref, generation,
                         sentFingerprint, sentSequence](
                            const CalDavClient::Response& r) {
                            if (generation != m_syncGeneration) {
                                syncRunStale(generation);
                                return;
                            }
                            run->retries += qMax(0, r.attempts - 1);
                            if (r.status == 412) {
                                // Learn the server's current etag
                                // (or that it is gone) so Keep Mine
                                // can push guarded, never blind.
                                m_caldav.fetchEtag(
                                    QUrl(putHref),
                                    [this, run, step, masterId,
                                     generation](
                                        const CalDavClient::Response& fr) {
                                    if (generation != m_syncGeneration) {
                                        syncRunStale(generation);
                                        return;
                                    }
                                    run->retries +=
                                        qMax(0, fr.attempts - 1);
                                    for (QVariant& v : m_events) {
                                        QVariantMap m = v.toMap();
                                        if (m.value(QStringLiteral("id"))
                                                .toString() != masterId)
                                            continue;
                                        m[QStringLiteral("conflict")] = true;
                                        m[QStringLiteral("conflictKind")] =
                                            fr.status == 404
                                                ? QStringLiteral("deleted")
                                                : QStringLiteral("modified");
                                        m[QStringLiteral("conflictEtag")] =
                                            fr.etag;
                                        v = m;
                                    }
                                    ++run->conflictCount;
                                    if (fr.authFailed || fr.offline)
                                        run->noteResponse(fr);
                                    (*step)();
                                });
                                return;
                            }
                            if (!r.error.isEmpty()) {
                                run->noteResponse(r);
                                (*step)();
                                return;
                            }
                            ++run->pushed;
                            // An edit that landed while the PUT was
                            // in flight must stay dirty: only clear
                            // when the content is exactly what was
                            // sent.
                            const bool unchanged =
                                resourceFingerprint(m_events, masterId)
                                == sentFingerprint;
                            for (QVariant& v : m_events) {
                                QVariantMap m = v.toMap();
                                const bool isMaster =
                                    m.value(QStringLiteral("id")).toString()
                                    == masterId;
                                const bool isOverride =
                                    m.value(QStringLiteral("recurrenceId"))
                                        .toString() == masterId;
                                if (!isMaster && !isOverride) continue;
                                if (unchanged)
                                    m[QStringLiteral("dirty")] = false;
                                if (isMaster) {
                                    m[QStringLiteral("href")] =
                                        r.finalUrl.isEmpty()
                                            ? putHref : r.finalUrl;
                                    // No ETag header: leave blank so
                                    // the next pull refreshes it
                                    // (and the unguarded-PUT guard
                                    // above covers edits meanwhile).
                                    m[QStringLiteral("etag")] = r.etag;
                                    m[QStringLiteral("sequence")] =
                                        sentSequence;
                                    m[QStringLiteral("forcePush")] = false;
                                }
                                v = m;
                            }
                            (*step)();
                        });
                };
                (*step)();
            };

            *pullNext = [this, run, pullNext, pushAll, finish, generation](int calIndex) {
                if (generation != m_syncGeneration) {
                    syncRunStale(generation);
                    return;
                }
                if (run->abort) { finish(); return; }
                if (calIndex >= m_calendars.size()) {
                    (*pushAll)();
                    return;
                }
                const QVariantMap cal = m_calendars[calIndex].toMap();
                const QString calHref =
                    cal.value(QStringLiteral("href")).toString();
                const QStringList comps =
                    cal.value(QStringLiteral("components")).toStringList();
                const bool wantTodos = comps.isEmpty()
                    || comps.contains(QStringLiteral("VTODO"));
                const bool wantEvents = comps.isEmpty()
                    || comps.contains(QStringLiteral("VEVENT"));
                // 1) ETag listing for deletion detection.
                m_caldav.listEtags(QUrl(calHref),
                    [this, run, pullNext, finish, generation, calIndex,
                     cal, calHref, wantTodos, wantEvents](
                        const CalDavClient::Response& listResp) {
                    if (generation != m_syncGeneration) {
                        syncRunStale(generation);
                        return;
                    }
                    run->retries += qMax(0, listResp.attempts - 1);
                    QSet<QString> presentHrefs;
                    // The listing is only trusted for deletion
                    // detection when it really is a multistatus
                    // naming the collection itself. Anything else
                    // (proxy page, truncation, wrong URL) must not
                    // read as "every event was deleted".
                    bool listingOk = false;
                    if (listResp.status == 207) {
                        bool parsed = false;
                        bool sawSelf = false;
                        QMap<QString, QString> etagByHref;
                        for (const auto& res : CalDavClient::parseMultistatus(
                                 listResp.body, QUrl(calHref), &parsed)) {
                            if (res.href.isEmpty()) continue;
                            if (normHref(res.href) == normHref(calHref)) {
                                sawSelf = true;
                                continue;
                            }
                            presentHrefs.insert(normHref(res.href));
                            if (!res.etag.isEmpty())
                                etagByHref[normHref(res.href)] = res.etag;
                        }
                        listingOk = parsed && sawSelf;
                        if (!listingOk)
                            run->noteError(QStringLiteral(
                                "The calendar listing from %1 could "
                                "not be trusted, so server-side "
                                "deletions were not applied this sync.")
                                .arg(QUrl(calHref).host()));
                        // Fill tombstone etags learned from the
                        // listing so DELETE can stay If-Match
                        // guarded even when the local copy never
                        // learned an etag.
                        for (QVariant& tv : m_tombstones) {
                            QVariantMap tomb = tv.toMap();
                            if (!tomb.value(QStringLiteral("etag"))
                                     .toString().isEmpty())
                                continue;
                            const QString etag = etagByHref.value(
                                normHref(tomb.value(
                                    QStringLiteral("href")).toString()));
                            if (!etag.isEmpty()) {
                                tomb[QStringLiteral("etag")] = etag;
                                tv = tomb;
                            }
                        }
                    } else {
                        run->noteResponse(listResp);
                    }
                    if (run->abort) { finish(); return; }
                    auto queryTodos = std::make_shared<std::function<void()>>();
                    auto reconcile = [this, run, cal, calHref](
                                         const CalDavClient::Response& r) {
                        run->retries += qMax(0, r.attempts - 1);
                        if (r.status != 207) {
                            if (r.error.isEmpty())
                                run->noteError(QStringLiteral(
                                    "Calendar query failed (HTTP %1).")
                                    .arg(r.status));
                            else
                                run->noteResponse(r);
                            return;
                        }
                        bool parsedOk = false;
                        const auto resources = CalDavClient::parseMultistatus(
                            r.body, QUrl(calHref), &parsedOk);
                        if (!parsedOk) {
                            run->noteError(QStringLiteral(
                                "The calendar query answer from %1 was "
                                "not a CalDAV response; nothing was "
                                "pulled from it.")
                                .arg(QUrl(calHref).host()));
                            return;
                        }
                        const QString self = selfEmail();
                        for (const auto& res : resources) {
                            // Locally deleted, DELETE not yet pushed:
                            // do not resurrect it from the pull.
                            bool tombstoned = false;
                            for (const QVariant& tv : m_tombstones)
                                if (normHref(tv.toMap()
                                        .value(QStringLiteral("href"))
                                        .toString())
                                    == normHref(res.href))
                                    tombstoned = true;
                            if (tombstoned) continue;
                            if (res.calendarData.trimmed().isEmpty()) continue;
                            ICal::Calendar parsed;
                            QString parseError;
                            int skippedHere = 0;
                            if (!ICal::parse(res.calendarData, parsed,
                                             parseError, &skippedHere)) {
                                run->noteError(QStringLiteral(
                                    "%1 (%2)").arg(parseError, res.href));
                                continue;
                            }
                            run->skipped += skippedHere;
                            // Group components by UID (master+overrides).
                            QMap<QString, QList<ICal::Component>> byUid;
                            for (const auto& comp : parsed.components)
                                byUid[comp.value(QStringLiteral("UID"))] << comp;
                            for (auto it = byUid.constBegin();
                                 it != byUid.constEnd(); ++it) {
                                const QString uid = it.key();
                                if (uid.isEmpty()) {
                                    // No UID: cannot reconcile safely
                                    // (every such item would collide).
                                    ++run->skipped;
                                    continue;
                                }
                                // Existing local master for this UID
                                // in THIS calendar (the same UID may
                                // legitimately exist in another).
                                int existingIdx = -1;
                                for (int i = 0; i < m_events.size(); ++i) {
                                    const QVariantMap m = m_events[i].toMap();
                                    if (m.value(QStringLiteral("uid")).toString()
                                            == uid
                                        && m.value(QStringLiteral("recurrenceId"))
                                               .toString().isEmpty()
                                        && (m.value(QStringLiteral("calendarHref"))
                                                .toString() == calHref
                                            || m.value(QStringLiteral("calendarHref"))
                                                   .toString().isEmpty())) {
                                        existingIdx = i;
                                        break;
                                    }
                                }
                                if (existingIdx >= 0) {
                                    const QString existingHref =
                                        m_events[existingIdx].toMap()
                                            .value(QStringLiteral("href"))
                                            .toString();
                                    if (!existingHref.isEmpty()
                                        && !res.href.isEmpty()
                                        && normHref(existingHref)
                                               != normHref(res.href)) {
                                        // Same UID, two server
                                        // resources: merging them
                                        // would silently drop one.
                                        run->noteError(QStringLiteral(
                                            "Two server items share UID "
                                            "%1 (%2 and %3); the second "
                                            "was not merged over the "
                                            "first.")
                                            .arg(uid, existingHref,
                                                 res.href));
                                        ++run->skipped;
                                        continue;
                                    }
                                }
                                QVariantMap existing = existingIdx >= 0
                                    ? m_events[existingIdx].toMap()
                                    : QVariantMap();
                                const bool localDirty = existingIdx >= 0
                                    && groupDirty(m_events, existing);
                                const QString localEtag =
                                    existing.value(QStringLiteral("etag")).toString();
                                if (existingIdx >= 0 && !res.etag.isEmpty()
                                    && res.etag == localEtag && !localDirty)
                                    continue; // unchanged
                                if (existingIdx >= 0
                                    && existing.value(QStringLiteral("conflict"))
                                           .toBool())
                                    continue; // awaiting user decision
                                if (existingIdx >= 0 && localDirty
                                    && !res.etag.isEmpty()
                                    && res.etag != localEtag) {
                                    // Both sides changed: conflict,
                                    // keep local, remember server etag.
                                    existing[QStringLiteral("conflict")] = true;
                                    existing[QStringLiteral("conflictKind")] =
                                        QStringLiteral("modified");
                                    existing[QStringLiteral("conflictEtag")] =
                                        res.etag;
                                    m_events[existingIdx] = existing;
                                    ++run->conflictCount;
                                    continue;
                                }
                                if (existingIdx >= 0 && localDirty)
                                    continue; // server unchanged; push wins
                                // A resource with overrides but no
                                // master, or with several masters,
                                // cannot be modelled without
                                // inventing/dropping data: skip it
                                // loudly instead of self-referencing
                                // an override as its own master.
                                int masterCount = 0;
                                for (const auto& comp : it.value())
                                    if (!comp.first(QStringLiteral(
                                            "RECURRENCE-ID")))
                                        ++masterCount;
                                bool masterUsable = false;
                                for (const auto& comp : it.value())
                                    if (!comp.first(QStringLiteral(
                                            "RECURRENCE-ID"))
                                        && !componentToMap(comp, self)
                                                .isEmpty())
                                        masterUsable = true;
                                if (masterCount == 1 && !masterUsable) {
                                    // Master has no usable date:
                                    // inserting only its overrides
                                    // would orphan them.
                                    ++run->skipped;
                                    continue;
                                }
                                if (masterCount != 1) {
                                    run->noteError(QStringLiteral(
                                        "Server item %1 has %2 master "
                                        "component(s) for UID %3; it "
                                        "was skipped rather than "
                                        "guessed at.")
                                        .arg(res.href)
                                        .arg(masterCount).arg(uid));
                                    ++run->skipped;
                                    continue;
                                }
                                // Replace the local group with the
                                // server copy, keeping local id/colour.
                                QString masterId = existingIdx >= 0
                                    ? existing.value(QStringLiteral("id")).toString()
                                    : newId();
                                const QString color = existingIdx >= 0
                                    ? existing.value(QStringLiteral("color")).toString()
                                    : nearestColorKey(
                                          cal.value(QStringLiteral("color")).toString(),
                                          int(qHash(calHref) % 6));
                                if (existingIdx >= 0) {
                                    for (int j = m_events.size() - 1; j >= 0; --j) {
                                        const QVariantMap o = m_events[j].toMap();
                                        if (o.value(QStringLiteral("id")).toString()
                                                == masterId
                                            || o.value(QStringLiteral("recurrenceId"))
                                                   .toString() == masterId)
                                            m_events.removeAt(j);
                                    }
                                }
                                bool anyInserted = false;
                                for (const auto& comp : it.value()) {
                                    QVariantMap m = componentToMap(comp, self);
                                    if (m.isEmpty()) { ++run->skipped; continue; }
                                    const bool isOverride =
                                        !m.value(QStringLiteral("originalDate"))
                                             .toString().isEmpty();
                                    m[QStringLiteral("id")] =
                                        isOverride ? newId() : masterId;
                                    m[QStringLiteral("recurrenceId")] =
                                        isOverride ? masterId : QString();
                                    m[QStringLiteral("href")] = res.href;
                                    m[QStringLiteral("etag")] = res.etag;
                                    m[QStringLiteral("calendarHref")] = calHref;
                                    m[QStringLiteral("calendarName")] =
                                        cal.value(QStringLiteral("name"));
                                    m[QStringLiteral("color")] = color;
                                    m[QStringLiteral("rawTimezones")] =
                                        parsed.rawTimezones;
                                    m[QStringLiteral("dirty")] = false;
                                    m[QStringLiteral("conflict")] = false;
                                    const QString now = QDateTime::currentDateTime()
                                        .toString(Qt::ISODate);
                                    m[QStringLiteral("created")] = now;
                                    m[QStringLiteral("updated")] = now;
                                    m_events << normalize(m);
                                    anyInserted = true;
                                }
                                if (anyInserted) ++run->pulled;
                            }
                        }
                    };
                    *queryTodos = [this, run, pullNext, calIndex, calHref,
                                   wantTodos, reconcile, presentHrefs,
                                   listingOk, generation]() {
                        auto afterQueries = [this, run, pullNext, calIndex,
                                             calHref, presentHrefs,
                                             listingOk, generation]() {
                            if (generation != m_syncGeneration) {
                                syncRunStale(generation);
                                return;
                            }
                            // Server-side deletions: local synced
                            // masters whose href vanished from the
                            // collection listing.
                            if (listingOk && !run->abort) {
                                for (int j = m_events.size() - 1; j >= 0; --j) {
                                    QVariantMap m = m_events[j].toMap();
                                    if (m.value(QStringLiteral("calendarHref"))
                                            .toString() != calHref)
                                        continue;
                                    if (!m.value(QStringLiteral("recurrenceId"))
                                             .toString().isEmpty())
                                        continue;
                                    const QString href =
                                        m.value(QStringLiteral("href")).toString();
                                    if (href.isEmpty()
                                        || presentHrefs.contains(normHref(href)))
                                        continue;
                                    if (groupDirty(m_events, m)) {
                                        if (m.value(QStringLiteral("conflict"))
                                                .toBool())
                                            continue;
                                        m[QStringLiteral("conflict")] = true;
                                        m[QStringLiteral("conflictKind")] =
                                            QStringLiteral("deleted");
                                        m[QStringLiteral("conflictEtag")] =
                                            QString();
                                        m_events[j] = m;
                                        ++run->conflictCount;
                                        continue;
                                    }
                                    const QString id =
                                        m.value(QStringLiteral("id")).toString();
                                    for (int k = m_events.size() - 1; k >= 0; --k) {
                                        const QVariantMap o = m_events[k].toMap();
                                        if (o.value(QStringLiteral("id")).toString() == id
                                            || o.value(QStringLiteral("recurrenceId"))
                                                   .toString() == id)
                                            m_events.removeAt(k);
                                    }
                                    ++run->deleted;
                                    j = qMin(j, int(m_events.size()));
                                }
                            }
                            (*pullNext)(calIndex + 1);
                        };
                        if (!wantTodos) { afterQueries(); return; }
                        m_caldav.calendarQuery(
                            QUrl(calHref), true, {}, {},
                            [this, reconcile, afterQueries, generation](
                                const CalDavClient::Response& r) {
                                if (generation != m_syncGeneration) {
                                    syncRunStale(generation);
                                    return;
                                }
                                reconcile(r);
                                afterQueries();
                            });
                    };
                    if (!wantEvents) { (*queryTodos)(); return; }
                    const QDateTime now = QDateTime::currentDateTimeUtc();
                    m_caldav.calendarQuery(
                        QUrl(calHref), false,
                        now.addDays(-370), now.addDays(1095),
                        [this, reconcile, queryTodos, generation](
                            const CalDavClient::Response& r) {
                            if (generation != m_syncGeneration) {
                                syncRunStale(generation);
                                return;
                            }
                            reconcile(r);
                            (*queryTodos)();
                        });
                });
            };
            (*pullNext)(0);
        });
    });
}
