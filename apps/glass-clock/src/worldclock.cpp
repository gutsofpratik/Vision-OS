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
} // namespace WorldClock
