#include "worldclock.h"
#include <QTimeZone>

namespace WorldClock {
namespace {
QString offsetLabel(int seconds) {
    const int sign = seconds < 0 ? -1 : 1;
    const int a = qAbs(seconds);
    return QStringLiteral("%1%2:%3")
        .arg(sign < 0 ? QStringLiteral("-") : QStringLiteral("+"))
        .arg(a / 3600, 2, 10, QLatin1Char('0'))
        .arg((a % 3600) / 60, 2, 10, QLatin1Char('0'));
}
QString spanLabel(int seconds) { // "1h", "30m", "5h 30m"
    const int a = qAbs(seconds);
    const int h = a / 3600, m = (a % 3600) / 60;
    if (h > 0 && m > 0)
        return QStringLiteral("%1h %2m").arg(h).arg(m);
    if (h > 0) return QStringLiteral("%1h").arg(h);
    return QStringLiteral("%1m").arg(m);
}
QString diffLabel(int diffSeconds) {
    if (diffSeconds == 0) return QStringLiteral("same time as you");
    return spanLabel(diffSeconds)
        + (diffSeconds > 0 ? QStringLiteral(" ahead of you")
                           : QStringLiteral(" behind you"));
}
// "Clocks go forward 1h · Sun 8 Mar" for the next tz
// transition after utcNow, "" when the zone has none ahead
// (fixed offset). The date is the transition's local date in
// that zone; the wall time at the jump is ambiguous by
// construction, so only the date is stated.
QString nextChangeLabel(const QTimeZone& tz,
                        const QDateTime& utcNow,
                        const QDateTime& there) {
    const QTimeZone::OffsetData next = tz.nextTransition(utcNow);
    if (!next.atUtc.isValid()) return QString();
    const int delta = next.offsetFromUtc - tz.offsetFromUtc(utcNow);
    if (delta == 0) return QString();
    const QDateTime when = next.atUtc.toTimeZone(tz);
    QString date = when.toString(QStringLiteral("ddd d MMM"));
    if (when.date().year() != there.date().year())
        date += QStringLiteral(" %1").arg(when.date().year());
    return QStringLiteral("Clocks go %1 %2 · %3")
        .arg(delta > 0 ? QStringLiteral("forward")
                       : QStringLiteral("back"),
             spanLabel(delta), date);
}
} // namespace

void splitZone(const QString& id, QString& city, QString& region) {
    const QStringList parts = id.split(QLatin1Char('/'));
    city = parts.last();
    city.replace(QLatin1Char('_'), QLatin1Char(' '));
    region = parts.size() > 1 ? parts.at(parts.size() - 2) : QString();
    region.replace(QLatin1Char('_'), QLatin1Char(' '));
}

QVariantMap row(const QString& id, const QDateTime& utcNow,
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
    const int localOffset = int(localNow.offsetFromUtc());
    return {{QStringLiteral("id"), id},
            {QStringLiteral("city"), city},
            {QStringLiteral("region"), region},
            {QStringLiteral("time"),
             there.toString(QStringLiteral("HH:mm"))},
            {QStringLiteral("day"), day},
            {QStringLiteral("offset"), offsetLabel(offset)},
            {QStringLiteral("diff"), diffLabel(offset - localOffset)},
            {QStringLiteral("abbrev"), tz.abbreviation(utcNow)},
            {QStringLiteral("dst"), tz.isDaylightTime(utcNow)},
            {QStringLiteral("nextChange"),
             nextChangeLabel(tz, utcNow, there)},
            {QStringLiteral("added"), added}};
}
QVariantMap meetingTimes(const QStringList& zoneIds,
                         const QString& sourceId,
                         const QDate& date, const QTime& time) {
    auto refuse = [](const QString& error) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), error},
                           {QStringLiteral("note"), QString()},
                           {QStringLiteral("rows"), QVariantList()}};
    };
    const QTimeZone source(sourceId.toUtf8());
    if (!source.isValid() || !date.isValid() || !time.isValid())
        return refuse(QStringLiteral(
            "Pick a real date, time and city first."));
    QString sourceCity, sourceRegion;
    splitZone(sourceId, sourceCity, sourceRegion);
    // The instant Qt picks for this wall time in the source
    // zone. In a spring-forward gap that instant's wall time
    // differs from the request -- the requested time never
    // happens there, so refuse instead of converting a
    // different time than the one typed.
    const QDateTime picked(date, time, source);
    const QDateTime roundTrip = picked.toTimeZone(source);
    if (roundTrip.date() != date || roundTrip.time() != time)
        return refuse(QStringLiteral(
            "%1 does not occur in %2 on %3 -- clocks jump over "
            "it. Pick another time.")
                          .arg(time.toString(QStringLiteral("HH:mm")),
                               sourceCity,
                               date.toString(
                                   QStringLiteral("ddd d MMM yyyy"))));
    // Fall-back overlap: another UTC instant carries the same
    // wall time in the source zone. Probe the offsets in force
    // around the picked instant and test each candidate.
    const QDateTime wallAsUtc(date, time, QTimeZone::utc());
    bool ambiguous = false;
    for (int probe = -3 * 3600; probe <= 3 * 3600; probe += 1800) {
        const int offset = source.offsetFromUtc(
            picked.toUTC().addSecs(probe));
        const QDateTime candidate = wallAsUtc.addSecs(-offset);
        if (candidate != picked.toUTC()) {
            const QDateTime there = candidate.toTimeZone(source);
            if (there.date() == date && there.time() == time)
                ambiguous = true;
        }
    }
    QVariantList rows;
    QStringList seen;
    for (const QString& id : zoneIds) {
        if (seen.contains(id)) continue;
        seen << id;
        const QTimeZone tz(id.toUtf8());
        if (!tz.isValid()) continue;
        const QDateTime there = picked.toTimeZone(tz);
        QString city, region;
        splitZone(id, city, region);
        const int dayShift = int(date.daysTo(there.date()));
        const QString dayLabel =
            dayShift == 0 ? QStringLiteral("same day")
            : dayShift == 1 ? QStringLiteral("next day")
            : dayShift == -1 ? QStringLiteral("previous day")
            : QStringLiteral("%1%2 days")
                  .arg(dayShift > 0 ? QStringLiteral("+")
                                    : QString())
                  .arg(dayShift);
        rows << QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("city"), city},
            {QStringLiteral("region"), region},
            {QStringLiteral("time"),
             there.toString(QStringLiteral("HH:mm"))},
            {QStringLiteral("date"),
             there.toString(QStringLiteral("ddd d MMM"))},
            {QStringLiteral("dayShift"), dayShift},
            {QStringLiteral("dayLabel"), dayLabel},
            {QStringLiteral("abbrev"),
             tz.abbreviation(picked.toUTC())},
            {QStringLiteral("dst"),
             tz.isDaylightTime(picked.toUTC())},
            {QStringLiteral("offset"),
             offsetLabel(tz.offsetFromUtc(picked.toUTC()))},
            {QStringLiteral("source"), id == sourceId}};
    }
    if (rows.isEmpty())
        return refuse(QStringLiteral(
            "Add a city first -- there is nothing to convert "
            "across yet."));
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("error"), QString()},
            {QStringLiteral("note"),
             ambiguous
                 ? QStringLiteral(
                       "%1 occurs twice in %2 that day (clocks "
                       "go back) -- showing the first occurrence.")
                       .arg(time.toString(QStringLiteral("HH:mm")),
                            sourceCity)
                 : QString()},
            {QStringLiteral("rows"), rows}};
}

} // namespace WorldClock
