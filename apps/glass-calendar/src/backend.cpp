#include "backend.h"
#include "icalendar.h"
#include <QDate>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QTime>
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#ifdef GLASS_HAVE_QTKEYCHAIN
#include <qt6keychain/keychain.h>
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
    for (const char* key : {"dirty", "conflict"})
        if (!m.contains(QLatin1String(key))) m[QLatin1String(key)] = false;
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
            // YYYYMMDD or YYYYMMDDTHHMMSS[Z] (treated as local wall
            // time; this calendar has no time-zone support yet).
            const QString digits = QString(value).remove(QLatin1Char('-'))
                                       .remove(QLatin1Char(':'));
            rule.until = QDate::fromString(digits.left(8), QStringLiteral("yyyyMMdd"));
            if (!rule.until.isValid()) {
                error = QStringLiteral("recurrence end date '%1' is not a date").arg(value);
                return false;
            }
            if (digits.size() > 8) {
                const QString t = digits.mid(9, 6);
                rule.untilTime = QTime::fromString(t, QStringLiteral("HHmmss"));
                if (!rule.untilTime.isValid()) rule.untilTime = QTime();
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
    else if (rule.until.isValid())
        parts.append(QStringLiteral("UNTIL=")
                     + rule.until.toString(QStringLiteral("yyyyMMdd")));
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
            QList<int> months = rule.byMonth;
            if (months.isEmpty())
                months = (rule.byDay.isEmpty() && rule.byMonthDay.isEmpty())
                    ? QList<int>{dtstart.month()}
                    : QList<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
            for (int m : months)
                candidates += monthCandidates(year, m, rule, dtstart.day());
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
        base += QStringLiteral(" on %1").arg(dtstart.toString(QStringLiteral("d MMMM")));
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

CalendarBackend::CalendarBackend(QObject* parent) : QObject(parent) {
    for (const QVariant& v : loadList(QStringLiteral("events.json")))
        m_events << normalize(v.toMap());
    std::sort(m_events.begin(), m_events.end(), eventLess);
    loadSyncState();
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
QVariantList CalendarBackend::eventsInRange(const QString& from,
                                            const QString& to) const {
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
        auto emitOccurrence = [&](const QDate& occ, bool recurring) {
            QVariantMap o = m;
            o[QStringLiteral("date")] = occ.toString(Qt::ISODate);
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
            if (date >= fromDate && date <= end)
                emitOccurrence(date, isOverride);
            continue;
        }
        RRule rule; QString error;
        if (!parseRRule(rruleText, rule, error)) {
            // A stored rule that no longer parses (hand-edited file):
            // show the master once on its date rather than vanishing.
            if (date >= fromDate && date <= end) emitOccurrence(date, false);
            continue;
        }
        const QTime eventTime = QTime::fromString(
            m.value(QStringLiteral("time")).toString(), QStringLiteral("HH:mm"));
        const QStringList exdates =
            m.value(QStringLiteral("exdates")).toStringList();
        const QString id = m.value(QStringLiteral("id")).toString();
        for (const QDate& occ :
             expandDates(date, eventTime, rule, fromDate, end)) {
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
    return eventsInRange(date, date);
}
QVariantList CalendarBackend::upcoming(const QString& fromDate, int limit) const {
    const QDate from = QDate::fromString(fromDate, Qt::ISODate);
    if (!from.isValid()) return {};
    QVariantList out = eventsInRange(
        fromDate, from.addDays(731).toString(Qt::ISODate));
    if (limit > 0 && out.size() > limit) out = out.mid(0, limit);
    return out;
}
QVariantList CalendarBackend::search(const QString& query) const {
    const QString q = query.trimmed();
    if (q.isEmpty()) return {};
    // One hit per series (not per occurrence), dated at its next
    // occurrence from today when one exists within two years.
    QVariantList out;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("title")).toString().contains(q, Qt::CaseInsensitive)
            && !m.value(QStringLiteral("location")).toString().contains(q, Qt::CaseInsensitive)
            && !m.value(QStringLiteral("notes")).toString().contains(q, Qt::CaseInsensitive))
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
        if (!rruleText.isEmpty()) {
            const QDate start = QDate::fromString(
                m.value(QStringLiteral("date")).toString(), Qt::ISODate);
            RRule rule; QString error;
            if (start.isValid() && parseRRule(rruleText, rule, error)) {
                const QDate from = qMax(start, QDate::currentDate());
                const QList<QDate> next = expandDates(
                    start,
                    QTime::fromString(m.value(QStringLiteral("time")).toString(),
                                      QStringLiteral("HH:mm")),
                    rule, from, from.addDays(731));
                const QStringList exdates =
                    m.value(QStringLiteral("exdates")).toStringList();
                for (const QDate& d : next) {
                    const QString iso = d.toString(Qt::ISODate);
                    if (exdates.contains(iso)) continue;
                    hit[QStringLiteral("date")] = iso;
                    hit[QStringLiteral("occurrenceDate")] = iso;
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
QString CalendarBackend::addEventEx(const QString& title, const QString& date,
                                    const QString& time, const QString& endTime,
                                    const QString& location, const QString& notes,
                                    const QString& color, const QString& rrule,
                                    const QStringList& exdates) {
    QVariantMap m;
    if (!validate(title, date, time, endTime, m)) return QString();
    if (!validateRecurrenceFields(rrule, date, exdates, m)) return QString();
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
                      QString(), QStringList());
}
bool CalendarBackend::updateEventEx(const QString& id, const QString& title,
                                    const QString& date, const QString& time,
                                    const QString& endTime,
                                    const QString& location,
                                    const QString& notes, const QString& color,
                                    const QString& rrule,
                                    const QStringList& exdates,
                                    const QString& scope,
                                    const QString& occurrenceDate) {
    QVariantMap fields;
    if (!validate(title, date, time, endTime, fields)) return false;
    if (!validateRecurrenceFields(rrule, date, exdates, fields)) return false;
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
            const QDate newDate = QDate::fromString(date, Qt::ISODate);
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
            fresh[QStringLiteral("tzid")] = m.value(QStringLiteral("tzid"));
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
    // Preserve any existing recurrence: the legacy signature has no
    // rule to give, so it must not silently strip one.
    QString rrule; QStringList exdates;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            rrule = m.value(QStringLiteral("rrule")).toString();
            exdates = m.value(QStringLiteral("exdates")).toStringList();
            break;
        }
    }
    return updateEventEx(id, title, date, time, endTime, location, notes,
                         color, rrule, exdates, QStringLiteral("series"),
                         QString());
}
void CalendarBackend::removeEventEx(const QString& id, const QString& scope,
                                    const QString& occurrenceDate) {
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
            saveSyncState();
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
QString normHref(QString href) {
    href = QUrl::fromPercentEncoding(href.toUtf8());
    while (href.size() > 1 && href.endsWith(QLatin1Char('/')))
        href.chop(1);
    return href;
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
        for (auto it = p.params.constBegin(); it != p.params.constEnd(); ++it)
            line += QLatin1Char(';') + it.key() + QLatin1Char('=') + it.value();
        extra << line + QLatin1Char(':') + p.value;
    }
    m[QStringLiteral("extraProps")] = extra;
    m[QStringLiteral("rawSubcomponents")] = comp.rawSubcomponents;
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
        const QStringList head = line.left(colon).split(QLatin1Char(';'));
        ICal::Property p;
        p.name = head.first().toUpper();
        if (managedProps().contains(p.name)) continue;
        for (int i = 1; i < head.size(); ++i) {
            const int eq = head[i].indexOf(QLatin1Char('='));
            if (eq > 0)
                p.params[head[i].left(eq).toUpper()] = head[i].mid(eq + 1);
        }
        p.value = line.mid(colon + 1);
        comp.props.append(p);
    }
    comp.rawSubcomponents =
        m.value(QStringLiteral("rawSubcomponents")).toStringList();
    return comp;
}
} // namespace

bool CalendarBackend::accountConfigured() const {
    return !accountServer().isEmpty() && !accountUser().isEmpty();
}
QString CalendarBackend::accountServer() const {
    return m_account.value(QStringLiteral("server")).toString();
}
QString CalendarBackend::accountUser() const {
    return m_account.value(QStringLiteral("user")).toString();
}
QString CalendarBackend::accountEmail() const {
    return m_account.value(QStringLiteral("email")).toString();
}
QString CalendarBackend::selfEmail() const {
    QString email = accountEmail().trimmed().toLower();
    if (email.isEmpty() && accountUser().contains(QLatin1Char('@')))
        email = accountUser().trimmed().toLower();
    return email;
}
QString CalendarBackend::defaultCalendarHref() const {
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
    QVariantList out;
    for (const QVariant& v : m_events) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("conflict")).toBool()
            && m.value(QStringLiteral("recurrenceId")).toString().isEmpty())
            out << m;
    }
    return out;
}

void CalendarBackend::loadSyncState() {
    QFile f(dataFile(QStringLiteral("caldav.json")));
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            const QVariantMap root = doc.object().toVariantMap();
            m_account = root.value(QStringLiteral("account")).toMap();
            m_calendars = root.value(QStringLiteral("calendars")).toList();
            m_tombstones = root.value(QStringLiteral("tombstones")).toList();
            m_lastSync = root.value(QStringLiteral("lastSync")).toString();
        }
    }
    // Label where the password will come from, without reading it yet.
#ifdef GLASS_HAVE_QTKEYCHAIN
    m_passwordSource = QStringLiteral("system keychain (QtKeychain)");
#else
    if (!qEnvironmentVariableIsEmpty("GLASS_CALDAV_PASSWORD"))
        m_passwordSource = QStringLiteral(
            "environment variable GLASS_CALDAV_PASSWORD");
    else if (QFile::exists(passwordFilePath()))
        m_passwordSource = QStringLiteral(
            "private file (0600) in the app data folder — QtKeychain "
            "is not available in this build");
    else
        m_passwordSource = QStringLiteral(
            "not stored yet (QtKeychain is not available in this "
            "build; a private 0600 file will be used)");
#endif
    if (accountConfigured() && m_lastSync.isEmpty())
        m_syncStatus = QStringLiteral("Account configured — not synced yet.");
    else if (!m_lastSync.isEmpty())
        m_syncStatus = QStringLiteral("Last synced %1.").arg(m_lastSync);
}
void CalendarBackend::saveSyncState() {
    const QVariantMap root{
        {QStringLiteral("account"), m_account},
        {QStringLiteral("calendars"), m_calendars},
        {QStringLiteral("tombstones"), m_tombstones},
        {QStringLiteral("lastSync"), m_lastSync}};
    QSaveFile f(dataFile(QStringLiteral("caldav.json")));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject::fromVariantMap(root)).toJson());
        f.commit();
    }
}

void CalendarBackend::resolvePassword(std::function<void(const QString&)> cb) {
#ifdef GLASS_HAVE_QTKEYCHAIN
    auto* job = new QKeychain::ReadPasswordJob(
        QStringLiteral("Glass Calendar CalDAV"), this);
    job->setKey(accountUser() + QLatin1Char('@') + accountServer());
    connect(job, &QKeychain::Job::finished, this,
            [this, job, cb](QKeychain::Job*) {
        if (job->error() == QKeychain::NoError
            && !job->textData().isEmpty()) {
            m_passwordSource = QStringLiteral("system keychain (QtKeychain)");
            cb(job->textData());
            return;
        }
        const QString env = qEnvironmentVariable("GLASS_CALDAV_PASSWORD");
        if (!env.isEmpty()) {
            m_passwordSource = QStringLiteral(
                "environment variable GLASS_CALDAV_PASSWORD");
            cb(env);
            return;
        }
        cb(QString());
    });
    job->start();
#else
    const QString env = qEnvironmentVariable("GLASS_CALDAV_PASSWORD");
    if (!env.isEmpty()) {
        m_passwordSource = QStringLiteral(
            "environment variable GLASS_CALDAV_PASSWORD");
        cb(env);
        return;
    }
    QFile f(passwordFilePath());
    if (f.open(QIODevice::ReadOnly)) {
        m_passwordSource = QStringLiteral(
            "private file (0600) in the app data folder — QtKeychain "
            "is not available in this build");
        cb(QString::fromUtf8(f.readAll()).trimmed());
        return;
    }
    cb(QString());
#endif
}

void CalendarBackend::storePassword(
    const QString& password, std::function<void(bool, const QString&)> cb) {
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
            cb(false, QStringLiteral("Could not store the password in "
                                     "the system keychain: %1")
                          .arg(job->errorString()));
        }
    });
    job->start();
#else
    if (!qEnvironmentVariableIsEmpty("GLASS_CALDAV_PASSWORD")) {
        // The environment wins at read time; writing the file would
        // silently do nothing, so say so instead.
        m_passwordSource = QStringLiteral(
            "environment variable GLASS_CALDAV_PASSWORD");
        cb(true, QString());
        return;
    }
    QFile f(passwordFilePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        cb(false, QStringLiteral("Could not write the password file in "
                                 "the app data folder."));
        return;
    }
    f.write(password.toUtf8());
    f.close();
    // Owner read/write only, whatever the umask said.
    QFile::setPermissions(passwordFilePath(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    m_passwordSource = QStringLiteral(
        "private file (0600) in the app data folder — QtKeychain is "
        "not available in this build");
    cb(true, QString());
#endif
}

bool CalendarBackend::connectAccount(const QString& server,
                                     const QString& user,
                                     const QString& email,
                                     const QString& password) {
    QString url = server.trimmed();
    if (!url.contains(QStringLiteral("://")))
        url = QStringLiteral("https://") + url;
    const QUrl parsed(url);
    if (!parsed.isValid() || parsed.host().isEmpty()
        || (parsed.scheme() != QStringLiteral("https")
            && parsed.scheme() != QStringLiteral("http"))) {
        m_syncError = QStringLiteral(
            "That server address is not a valid http(s) URL.");
        emit changed();
        return false;
    }
    if (user.trimmed().isEmpty()) {
        m_syncError = QStringLiteral("Enter the account username.");
        emit changed();
        return false;
    }
    m_account[QStringLiteral("server")] = url;
    m_account[QStringLiteral("user")] = user.trimmed();
    m_account[QStringLiteral("email")] = email.trimmed().toLower();
    saveSyncState();
    emit changed();
    if (!password.isEmpty()) {
        storePassword(password, [this](bool ok, const QString& error) {
            if (!ok) {
                m_syncError = error;
                emit changed();
                return;
            }
            startSync();
        });
    } else {
        startSync();
    }
    return true;
}

void CalendarBackend::removeAccount() {
#ifdef GLASS_HAVE_QTKEYCHAIN
    const QString keychainKey = accountUser() + QLatin1Char('@')
                              + accountServer();
#endif
    m_account.clear();
    m_calendars.clear();
    m_tombstones.clear();
    m_lastSync.clear();
    m_syncStatus = QStringLiteral(
        "Account removed. Synced events remain as local copies.");
    m_syncError.clear();
    for (QVariant& v : m_events) {
        QVariantMap m = v.toMap();
        for (const char* key : {"href", "etag", "calendarHref",
                                "calendarName", "conflictKind",
                                "conflictEtag"})
            m[QLatin1String(key)] = QString();
        m[QStringLiteral("dirty")] = false;
        m[QStringLiteral("conflict")] = false;
        v = m;
    }
#ifdef GLASS_HAVE_QTKEYCHAIN
    auto* job = new QKeychain::DeletePasswordJob(
        QStringLiteral("Glass Calendar CalDAV"), this);
    job->setKey(keychainKey);
    job->start(); // best-effort; account is detached either way
#else
    QFile::remove(passwordFilePath());
#endif
    saveSyncState();
    persist();
}

void CalendarBackend::setDefaultCalendar(const QString& href) {
    m_account[QStringLiteral("defaultCalendarHref")] = href;
    saveSyncState();
    emit changed();
}

void CalendarBackend::syncNow() { startSync(); }

bool CalendarBackend::respondToInvitation(const QString& eventId,
                                          const QString& response) {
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
    for (int i = 0; i < m_events.size(); ++i) {
        QVariantMap m = m_events[i].toMap();
        if (m.value(QStringLiteral("id")).toString() != eventId) continue;
        const QString kind = m.value(QStringLiteral("conflictKind")).toString();
        if (keepLocal) {
            if (kind == QStringLiteral("deleted")) {
                m[QStringLiteral("href")] = QString(); // recreate
                m[QStringLiteral("etag")] = QString();
            } else {
                // Push over the server's newer copy, guarded by its
                // current etag so a third change still 412s.
                m[QStringLiteral("etag")] =
                    m.value(QStringLiteral("conflictEtag"));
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
    QString firstError;
    bool offline = false;
    void noteError(const QString& error, bool isOffline = false) {
        if (firstError.isEmpty() && !error.isEmpty()) firstError = error;
        offline = offline || isOffline;
    }
};
} // namespace

void CalendarBackend::startSync() {
    if (m_syncing) return;
    if (!accountConfigured()) {
        m_syncError = QStringLiteral(
            "No calendar account is configured yet.");
        emit changed();
        return;
    }
    m_syncing = true;
    m_syncError.clear();
    m_syncStatus = QStringLiteral("Syncing…");
    emit changed();
    resolvePassword([this](const QString& password) {
        if (password.isEmpty()) {
            m_syncing = false;
            m_syncError = QStringLiteral(
                "No password is stored for this account. Open Calendar "
                "Accounts and enter it (source: %1).")
                              .arg(m_passwordSource);
            m_syncStatus = QStringLiteral("Not synced.");
            emit changed();
            return;
        }
        m_caldav.setCredentials(accountUser(), password);
        m_caldav.discover(QUrl(accountServer()),
                          [this](const CalDavClient::Discovery& d) {
            auto run = std::make_shared<SyncRun>();
            if (!d.ok) {
                m_syncing = false;
                m_syncError = d.error;
                m_syncStatus = d.offline
                    ? QStringLiteral("Offline — local events unchanged.")
                    : QStringLiteral("Sync failed.");
                emit changed();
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
            auto finish = [this, run]() {
                m_syncing = false;
                if (run->firstError.isEmpty()) {
                    m_lastSync = QDateTime::currentDateTime().toString(
                        QStringLiteral("d MMM yyyy, HH:mm"));
                    m_syncError.clear();
                    m_syncStatus = QStringLiteral(
                        "Synced %1 · %2 pulled, %3 pushed%4%5.")
                        .arg(m_lastSync).arg(run->pulled).arg(run->pushed)
                        .arg(run->deleted
                                 ? QStringLiteral(", %1 deleted").arg(run->deleted)
                                 : QString())
                        .arg(run->skipped
                                 ? QStringLiteral(" · %1 server item(s) "
                                                  "skipped (no usable date)")
                                       .arg(run->skipped)
                                 : QString());
                } else {
                    m_syncError = run->firstError;
                    m_syncStatus = run->offline
                        ? QStringLiteral("Offline — changes stay on this "
                                         "device until the next sync.")
                        : QStringLiteral("Sync finished with errors.");
                }
                if (run->conflictCount > 0)
                    m_syncStatus += QStringLiteral(
                        " %1 conflict(s) need your decision in Calendar "
                        "Accounts.").arg(run->conflictCount);
                saveSyncState();
                persist(); // also emits changed()
            };

            *pushAll = [this, run, finish]() {
                // Tombstones first, then dirty resources, one at a
                // time so etag updates land before the next request.
                // Each item is attempted once per run: a failure is
                // noted, the item stays queued/dirty for next sync,
                // and the chain moves on (never loops, never hangs).
                auto triedTombstones = std::make_shared<QSet<QString>>();
                auto triedDirty = std::make_shared<QSet<QString>>();
                auto step = std::make_shared<std::function<void()>>();
                *step = [this, run, finish, step, triedTombstones,
                         triedDirty]() {
                    for (const QVariant& tv : m_tombstones) {
                        const QVariantMap tomb = tv.toMap();
                        const QString href =
                            tomb.value(QStringLiteral("href")).toString();
                        if (triedTombstones->contains(href)) continue;
                        triedTombstones->insert(href);
                        QMap<QByteArray, QByteArray> headers;
                        const QString etag =
                            tomb.value(QStringLiteral("etag")).toString();
                        if (!etag.isEmpty())
                            headers["If-Match"] =
                                ('"' + etag + '"').toLatin1();
                        m_caldav.request(
                            "DELETE", QUrl(href), {}, {}, -1, headers,
                            [this, run, step, href](
                                const CalDavClient::Response& r) {
                                if (r.status == 404 || r.error.isEmpty()) {
                                    for (int i = m_tombstones.size() - 1;
                                         i >= 0; --i)
                                        if (m_tombstones[i].toMap()
                                                .value(QStringLiteral("href"))
                                                .toString() == href)
                                            m_tombstones.removeAt(i);
                                    if (r.status != 404) ++run->deleted;
                                } else {
                                    run->noteError(
                                        r.status == 412
                                            ? QStringLiteral(
                                                  "A deleted event changed "
                                                  "on the server, so it was "
                                                  "not deleted there; it "
                                                  "stays queued and the "
                                                  "server copy will reappear "
                                                  "on the next pull.")
                                            : r.error, r.offline);
                                }
                                saveSyncState();
                                (*step)();
                            });
                        return;
                    }
                    // Dirty masters (overrides ride with their master).
                    int idx = -1;
                    for (int i = 0; i < m_events.size(); ++i) {
                        const QVariantMap m = m_events[i].toMap();
                        if (m.value(QStringLiteral("dirty")).toBool()
                            && !m.value(QStringLiteral("conflict")).toBool()
                            && !triedDirty->contains(
                                   m.value(QStringLiteral("id")).toString())
                            && m.value(QStringLiteral("recurrenceId"))
                                   .toString().isEmpty()
                            && !m.value(QStringLiteral("calendarHref"))
                                    .toString().isEmpty()) {
                            idx = i;
                            break;
                        }
                    }
                    if (idx < 0) { finish(); return; }
                    QVariantMap master = m_events[idx].toMap();
                    const QString masterId =
                        master.value(QStringLiteral("id")).toString();
                    triedDirty->insert(masterId);
                    if (master.value(QStringLiteral("uid")).toString().isEmpty())
                        master[QStringLiteral("uid")] = newId();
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
                    QString href = master.value(QStringLiteral("href")).toString();
                    QMap<QByteArray, QByteArray> headers;
                    if (href.isEmpty()) {
                        QString base =
                            master.value(QStringLiteral("calendarHref")).toString();
                        if (!base.endsWith(QLatin1Char('/')))
                            base += QLatin1Char('/');
                        href = base + QString::fromLatin1(QUrl::toPercentEncoding(
                                          master.value(QStringLiteral("uid"))
                                              .toString()))
                             + QStringLiteral(".ics");
                        headers["If-None-Match"] = "*";
                    } else if (!master.value(QStringLiteral("etag"))
                                    .toString().isEmpty()) {
                        headers["If-Match"] =
                            ('"' + master.value(QStringLiteral("etag")).toString()
                             + '"').toLatin1();
                    }
                    m_caldav.request(
                        "PUT", QUrl(href),
                        ICal::serialize(cal).toUtf8(),
                        "text/calendar; charset=utf-8", -1, headers,
                        [this, run, step, masterId, href](
                            const CalDavClient::Response& r) {
                            for (QVariant& v : m_events) {
                                QVariantMap m = v.toMap();
                                const bool isMaster =
                                    m.value(QStringLiteral("id")).toString()
                                    == masterId;
                                const bool isOverride =
                                    m.value(QStringLiteral("recurrenceId"))
                                        .toString() == masterId;
                                if (!isMaster && !isOverride) continue;
                                if (r.error.isEmpty()) {
                                    m[QStringLiteral("dirty")] = false;
                                    if (isMaster) {
                                        m[QStringLiteral("href")] = href;
                                        // No ETag header: leave blank so
                                        // the next pull refreshes it.
                                        m[QStringLiteral("etag")] = r.etag;
                                    }
                                } else if (r.status == 412 && isMaster) {
                                    m[QStringLiteral("conflict")] = true;
                                    m[QStringLiteral("conflictKind")] =
                                        QStringLiteral("modified");
                                    ++run->conflictCount;
                                }
                                v = m;
                            }
                            if (r.error.isEmpty()) ++run->pushed;
                            else if (r.status != 412)
                                run->noteError(r.error, r.offline);
                            (*step)();
                        });
                };
                (*step)();
            };

            *pullNext = [this, run, pullNext, pushAll](int calIndex) {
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
                    [this, run, pullNext, calIndex, cal, calHref,
                     wantTodos, wantEvents](
                        const CalDavClient::Response& listResp) {
                    QSet<QString> presentHrefs;
                    bool listingOk = listResp.status == 207;
                    if (listingOk) {
                        for (const auto& res : CalDavClient::parseMultistatus(
                                 listResp.body, QUrl(calHref)))
                            if (!res.href.isEmpty()
                                && normHref(res.href) != normHref(calHref))
                                presentHrefs.insert(normHref(res.href));
                    } else {
                        run->noteError(listResp.error, listResp.offline);
                    }
                    auto queryTodos = std::make_shared<std::function<void()>>();
                    auto reconcile = [this, run, cal, calHref](
                                         const CalDavClient::Response& r) {
                        if (r.status != 207) {
                            run->noteError(r.error.isEmpty()
                                ? QStringLiteral("Calendar query failed "
                                                 "(HTTP %1).").arg(r.status)
                                : r.error, r.offline);
                            return;
                        }
                        const QString self = selfEmail();
                        for (const auto& res : CalDavClient::parseMultistatus(
                                 r.body, QUrl(calHref))) {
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
                                // Existing local master for this UID?
                                int existingIdx = -1;
                                for (int i = 0; i < m_events.size(); ++i) {
                                    const QVariantMap m = m_events[i].toMap();
                                    if (m.value(QStringLiteral("uid")).toString()
                                            == uid
                                        && m.value(QStringLiteral("recurrenceId"))
                                               .toString().isEmpty()) {
                                        existingIdx = i;
                                        break;
                                    }
                                }
                                QVariantMap existing = existingIdx >= 0
                                    ? m_events[existingIdx].toMap()
                                    : QVariantMap();
                                const bool localDirty =
                                    existing.value(QStringLiteral("dirty")).toBool();
                                const QString localEtag =
                                    existing.value(QStringLiteral("etag")).toString();
                                if (existingIdx >= 0 && !res.etag.isEmpty()
                                    && res.etag == localEtag && !localDirty)
                                    continue; // unchanged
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
                                   listingOk]() {
                        auto afterQueries = [this, run, pullNext, calIndex,
                                             calHref, presentHrefs,
                                             listingOk]() {
                            // Server-side deletions: local synced
                            // masters whose href vanished from the
                            // collection listing.
                            if (listingOk) {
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
                                    if (m.value(QStringLiteral("dirty")).toBool()) {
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
                            [reconcile, afterQueries](
                                const CalDavClient::Response& r) {
                                reconcile(r);
                                afterQueries();
                            });
                    };
                    if (!wantEvents) { (*queryTodos)(); return; }
                    const QDateTime now = QDateTime::currentDateTimeUtc();
                    m_caldav.calendarQuery(
                        QUrl(calHref), false,
                        now.addDays(-370), now.addDays(1095),
                        [reconcile, queryTodos](
                            const CalDavClient::Response& r) {
                            reconcile(r);
                            (*queryTodos)();
                        });
                });
            };
            (*pullNext)(0);
        });
    });
}
