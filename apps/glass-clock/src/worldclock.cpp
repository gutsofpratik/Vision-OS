#include "worldclock.h"
#include <QTimeZone>

namespace WorldClock {
namespace {
QString offsetLabel(int seconds) {
    const int sign = seconds < 0 ? -1 : 1;
    const int a = qAbs(seconds);
    QString label = QStringLiteral("%1%2:%3")
        .arg(sign < 0 ? QStringLiteral("-") : QStringLiteral("+"))
        .arg(a / 3600, 2, 10, QLatin1Char('0'))
        .arg((a % 3600) / 60, 2, 10, QLatin1Char('0'));
    // Backend batch1098: historical offsets are not always
    // minute-aligned (Amsterdam +00:19:32 until 1937, Monrovia
    // -00:44:30 until 1972) and the meeting planner accepts
    // any date -- truncating to "+00:19" stated an offset the
    // zone never had. Seconds show only when they exist, so
    // every modern label stays byte-identical.
    if (a % 60 != 0)
        label += QStringLiteral(":%1")
                     .arg(a % 60, 2, 10, QLatin1Char('0'));
    return label;
}
QString spanLabel(int seconds) { // "1h", "30m", "5h 30m", "44m 30s"
    const int a = qAbs(seconds);
    const int h = a / 3600, m = (a % 3600) / 60, s = a % 60;
    QStringList parts;
    if (h > 0) parts << QStringLiteral("%1h").arg(h);
    if (m > 0) parts << QStringLiteral("%1m").arg(m);
    // batch1098: a sub-minute remainder is part of the span
    // (Monrovia's 1972 jump was 44m30s, stated as "44m"; a
    // pure-seconds span read "0m"). Minute-aligned spans keep
    // their exact old form above.
    if (s > 0) parts << QStringLiteral("%1s").arg(s);
    return parts.isEmpty() ? QStringLiteral("0m")
                           : parts.join(QLatin1Char(' '));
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

QString searchKey(const QString& text) {
    // Decompose first so composed and decomposed spellings of
    // the same accented letter fold identically, then drop the
    // combining marks. Letters KD does not decompose get their
    // usual ASCII spelling (ß->ss, æ->ae, ø->o, þ->th ...).
    const QString decomposed =
        text.normalized(QString::NormalizationForm_KD);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing)
            continue;
        switch (c.unicode()) {
        case 0x00df: case 0x1e9e: out += QStringLiteral("ss"); continue;
        case 0x00e6: case 0x00c6: out += QStringLiteral("ae"); continue;
        case 0x0153: case 0x0152: out += QStringLiteral("oe"); continue;
        case 0x00f8: case 0x00d8: out += QLatin1Char('o'); continue;
        case 0x0111: case 0x0110:
        case 0x00f0: case 0x00d0: out += QLatin1Char('d'); continue;
        case 0x0142: case 0x0141: out += QLatin1Char('l'); continue;
        case 0x00fe: case 0x00de: out += QStringLiteral("th"); continue;
        case '\'': case 0x2019: case 0x02bc: continue; // N'Djamena
        case '_': case '-': case '/':
            out += QLatin1Char(' '); continue;
        default: break;
        }
        out += c;
    }
    // simplified() collapses the separator/whitespace runs the
    // folding above can create and trims the ends.
    return out.toCaseFolded().simplified();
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
    // Resolve the wall time ourselves (batch623): Qt's
    // QDateTime(date, time, zone) is invalid inside a
    // spring-forward gap -- and converting that invalid value
    // back kept the typed components, so the old round-trip
    // check never refused and every row converted a fabricated
    // instant -- and in a fall-back overlap Qt picks the
    // SECOND occurrence while the note promised the first.
    // Collect every offset in force near the wall time (probes
    // plus both sides of each nearby transition, so a whole
    // skipped day and half-hour steps are covered), keep the
    // candidate instants whose wall time in the source zone is
    // exactly the one typed, and convert the earliest. No
    // candidate means the time never occurs there: refuse
    // instead of converting a different time than typed.
    const QDateTime wallAsUtc(date, time, QTimeZone::utc());
    QList<int> offsets;
    auto addOffset = [&offsets](int offset) {
        if (!offsets.contains(offset)) offsets << offset;
    };
    for (int probe = -48 * 3600; probe <= 48 * 3600; probe += 3 * 3600)
        addOffset(source.offsetFromUtc(wallAsUtc.addSecs(probe)));
    QDateTime cursor = wallAsUtc.addSecs(-48 * 3600);
    for (int i = 0; i < 16; ++i) {
        const QTimeZone::OffsetData next = source.nextTransition(cursor);
        if (!next.atUtc.isValid()
            || next.atUtc > wallAsUtc.addSecs(48 * 3600))
            break;
        addOffset(next.offsetFromUtc);
        addOffset(source.offsetFromUtc(next.atUtc.addSecs(-1)));
        cursor = next.atUtc;
    }
    QDateTime picked;
    bool ambiguous = false;
    for (const int offset : offsets) {
        const QDateTime candidate = wallAsUtc.addSecs(-offset);
        const QDateTime there = candidate.toTimeZone(source);
        if (there.date() != date || there.time() != time) continue;
        if (!picked.isValid() || candidate < picked) {
            if (picked.isValid()) ambiguous = true;
            picked = candidate;
        } else if (candidate != picked) {
            ambiguous = true;
        }
    }
    if (!picked.isValid())
        return refuse(QStringLiteral(
            "%1 does not occur in %2 on %3 -- clocks jump over "
            "it. Pick another time.")
                          .arg(time.toString(QStringLiteral("HH:mm")),
                               sourceCity,
                               date.toString(
                                   QStringLiteral("ddd d MMM yyyy"))));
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
