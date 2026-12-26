#include "icalendar.h"
#include <QRegularExpression>
#include <QTimeZone>

namespace ICal {

const Property* Component::first(const QString& name) const {
    for (const Property& p : props)
        if (p.name == name) return &p;
    return nullptr;
}
QList<const Property*> Component::all(const QString& name) const {
    QList<const Property*> out;
    for (const Property& p : props)
        if (p.name == name) out.append(&p);
    return out;
}
QString Component::value(const QString& name) const {
    const Property* p = first(name);
    return p ? p->value : QString();
}
void Component::set(const QString& name, const QString& value,
                    const QMap<QString, QString>& params) {
    for (Property& p : props) {
        if (p.name == name) { p.value = value; p.params = params; return; }
    }
    props.append(Property{name, params, value});
}
void Component::removeAll(const QString& name) {
    for (int i = props.size() - 1; i >= 0; --i)
        if (props[i].name == name) props.removeAt(i);
}

QString escapeText(const QString& text) {
    QString out = text;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    out.replace(QLatin1Char(';'), QStringLiteral("\\;"));
    out.replace(QLatin1Char(','), QStringLiteral("\\,"));
    out.replace(QStringLiteral("\r\n"), QStringLiteral("\\n"));
    out.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    out.replace(QLatin1Char('\r'), QStringLiteral("\\n"));
    return out;
}
QString unescapeText(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        if (text[i] == QLatin1Char('\\') && i + 1 < text.size()) {
            const QChar n = text[++i];
            if (n == QLatin1Char('n') || n == QLatin1Char('N'))
                out += QLatin1Char('\n');
            else
                out += n; // \\ \; \, and anything else: literal char
        } else {
            out += text[i];
        }
    }
    return out;
}

// Split "NAME;PARAM=value;PARAM2=\"quoted;value\":the value" honoring
// quoted parameter values (which may contain ':' and ';').
static bool splitLine(const QString& line, Property& prop) {
    bool inQuotes = false;
    int colon = -1;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (c == QLatin1Char('"')) inQuotes = !inQuotes;
        else if (c == QLatin1Char(':') && !inQuotes) { colon = i; break; }
    }
    if (colon < 0) return false;
    const QString head = line.left(colon);
    prop.value = line.mid(colon + 1);
    // Split head on ';' outside quotes.
    QStringList parts;
    QString cur;
    inQuotes = false;
    for (const QChar c : head) {
        if (c == QLatin1Char('"')) { inQuotes = !inQuotes; cur += c; }
        else if (c == QLatin1Char(';') && !inQuotes) { parts << cur; cur.clear(); }
        else cur += c;
    }
    parts << cur;
    prop.name = parts.first().trimmed().toUpper();
    if (prop.name.isEmpty()) return false;
    for (int i = 1; i < parts.size(); ++i) {
        const int eq = parts[i].indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        QString v = parts[i].mid(eq + 1).trimmed();
        if (v.size() >= 2 && v.startsWith(QLatin1Char('"'))
            && v.endsWith(QLatin1Char('"')))
            v = v.mid(1, v.size() - 2);
        prop.params[parts[i].left(eq).trimmed().toUpper()] = v;
    }
    return true;
}

bool parse(const QString& text, Calendar& out, QString& error, int* skipped) {
    out = Calendar();
    if (skipped) *skipped = 0;
    // Unfold: CRLF (or LF) followed by space/tab continues the line.
    QStringList lines;
    for (QString raw : text.split(QRegularExpression(QStringLiteral("\r\n|\n|\r")))) {
        if ((raw.startsWith(QLatin1Char(' ')) || raw.startsWith(QLatin1Char('\t')))
            && !lines.isEmpty())
            lines.last() += raw.mid(1);
        else
            lines << raw;
    }
    bool inCalendar = false, sawCalendar = false;
    QStringList stack;          // component names, innermost last
    Component current;          // VEVENT/VTODO being built
    QStringList rawBlock;       // verbatim lines of a raw subcomponent
    int rawDepth = 0;
    for (const QString& line : lines) {
        if (line.trimmed().isEmpty()) continue;
        Property prop;
        if (!splitLine(line, prop)) {
            if (rawDepth > 0) rawBlock << line;
            continue; // tolerate junk lines outside components
        }
        const QString upperValue = prop.value.trimmed().toUpper();
        if (prop.name == QStringLiteral("BEGIN")) {
            if (rawDepth > 0) { rawBlock << line; ++rawDepth; continue; }
            if (upperValue == QStringLiteral("VCALENDAR")) {
                inCalendar = true; sawCalendar = true;
            } else if (inCalendar && (upperValue == QStringLiteral("VEVENT")
                                      || upperValue == QStringLiteral("VTODO"))) {
                current = Component();
                current.type = upperValue;
                stack << upperValue;
            } else if (inCalendar && !stack.isEmpty()) {
                // VALARM etc. inside an event: keep verbatim.
                rawBlock = QStringList{line};
                rawDepth = 1;
                stack << upperValue;
            } else if (inCalendar && upperValue == QStringLiteral("VTIMEZONE")) {
                rawBlock = QStringList{line};
                rawDepth = 1;
                stack << upperValue;
            } else if (inCalendar) {
                // VJOURNAL/VFREEBUSY/…: not synced by this app; skip
                // the whole block rather than misreading it.
                rawBlock.clear();
                rawDepth = 1;
                stack << upperValue;
                if (skipped) ++*skipped;
            }
            continue;
        }
        if (prop.name == QStringLiteral("END")) {
            if (rawDepth > 0) {
                if (!rawBlock.isEmpty()) rawBlock << line;
                if (--rawDepth == 0) {
                    const QString done = stack.isEmpty() ? QString()
                                                         : stack.takeLast();
                    if (done == QStringLiteral("VTIMEZONE"))
                        out.rawTimezones << rawBlock.join(QStringLiteral("\r\n"));
                    else if (!rawBlock.isEmpty() && !stack.isEmpty())
                        current.rawSubcomponents
                            << rawBlock.join(QStringLiteral("\r\n"));
                    rawBlock.clear();
                }
                continue;
            }
            if (upperValue == QStringLiteral("VCALENDAR")) {
                inCalendar = false;
            } else if ((upperValue == QStringLiteral("VEVENT")
                        || upperValue == QStringLiteral("VTODO"))
                       && !stack.isEmpty() && stack.last() == upperValue) {
                stack.removeLast();
                if (current.value(QStringLiteral("UID")).isEmpty()) {
                    if (skipped) ++*skipped; // no UID: cannot sync it
                } else {
                    out.components << current;
                }
                current = Component();
            }
            continue;
        }
        if (rawDepth > 0) {
            if (!rawBlock.isEmpty()) rawBlock << line;
            continue;
        }
        if (!stack.isEmpty()) {
            current.props << prop;
        } else if (inCalendar && prop.name == QStringLiteral("PRODID")) {
            out.prodId = prop.value;
        }
    }
    if (!sawCalendar) {
        error = QStringLiteral("the server returned data that is not "
                               "an iCalendar (VCALENDAR) object");
        return false;
    }
    return true;
}

static QString foldLine(const QString& line) {
    // Fold at 75 octets without splitting a UTF-8 sequence.
    const QByteArray bytes = line.toUtf8();
    if (bytes.size() <= 75) return line;
    QStringList chunks;
    int pos = 0, limit = 75;
    while (pos < bytes.size()) {
        int take = qMin(limit, int(bytes.size()) - pos);
        while (take > 0 && pos + take < bytes.size()
               && (uchar(bytes[pos + take]) & 0xC0) == 0x80)
            --take; // continuation byte: back off to the lead byte
        chunks << QString::fromUtf8(bytes.mid(pos, take));
        pos += take;
        limit = 74; // continuation lines start with one space
    }
    return chunks.join(QStringLiteral("\r\n "));
}

static QString propertyLine(const Property& p) {
    QString line = p.name;
    for (auto it = p.params.constBegin(); it != p.params.constEnd(); ++it) {
        QString v = it.value();
        if (v.contains(QLatin1Char(':')) || v.contains(QLatin1Char(';'))
            || v.contains(QLatin1Char(',')))
            v = QLatin1Char('"') + v + QLatin1Char('"');
        line += QLatin1Char(';') + it.key() + QLatin1Char('=') + v;
    }
    return line + QLatin1Char(':') + p.value;
}

QString serialize(const Calendar& cal) {
    QStringList lines;
    lines << QStringLiteral("BEGIN:VCALENDAR")
          << QStringLiteral("VERSION:2.0")
          << QStringLiteral("PRODID:-//GlassOS//Glass Calendar//EN")
          << QStringLiteral("CALSCALE:GREGORIAN");
    for (const QString& tz : cal.rawTimezones)
        lines << tz.split(QStringLiteral("\r\n"));
    for (const Component& c : cal.components) {
        lines << QStringLiteral("BEGIN:") + c.type;
        for (const Property& p : c.props) lines << propertyLine(p);
        for (const QString& raw : c.rawSubcomponents)
            lines << raw.split(QStringLiteral("\r\n"));
        lines << QStringLiteral("END:") + c.type;
    }
    lines << QStringLiteral("END:VCALENDAR");
    QStringList folded;
    for (const QString& l : lines) folded << foldLine(l);
    return folded.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}


// See icalendar.h. Anything unrecognised stays invalid: the wall
// time is then kept as-is and the name preserved verbatim.
QTimeZone resolveTimeZone(const QString& tzid) {
    QString name = tzid.trimmed();
    if (name.startsWith(QLatin1Char('/'))) name = name.mid(1);
    if (name.isEmpty()) return {};
    QTimeZone zone(name.toUtf8());
    if (zone.isValid()) return zone;
    static const QMap<QString, QString> windows = {
        {QStringLiteral("UTC"), QStringLiteral("Etc/UTC")},
        {QStringLiteral("GMT Standard Time"), QStringLiteral("Europe/London")},
        {QStringLiteral("W. Europe Standard Time"), QStringLiteral("Europe/Berlin")},
        {QStringLiteral("Romance Standard Time"), QStringLiteral("Europe/Paris")},
        {QStringLiteral("Central European Standard Time"), QStringLiteral("Europe/Budapest")},
        {QStringLiteral("E. Europe Standard Time"), QStringLiteral("Europe/Bucharest")},
        {QStringLiteral("FLE Standard Time"), QStringLiteral("Europe/Kyiv")},
        {QStringLiteral("Russian Standard Time"), QStringLiteral("Europe/Moscow")},
        {QStringLiteral("Turkey Standard Time"), QStringLiteral("Europe/Istanbul")},
        {QStringLiteral("Israel Standard Time"), QStringLiteral("Asia/Jerusalem")},
        {QStringLiteral("Arabic Standard Time"), QStringLiteral("Asia/Riyadh")},
        {QStringLiteral("India Standard Time"), QStringLiteral("Asia/Kolkata")},
        {QStringLiteral("China Standard Time"), QStringLiteral("Asia/Shanghai")},
        {QStringLiteral("Tokyo Standard Time"), QStringLiteral("Asia/Tokyo")},
        {QStringLiteral("Korea Standard Time"), QStringLiteral("Asia/Seoul")},
        {QStringLiteral("AUS Eastern Standard Time"), QStringLiteral("Australia/Sydney")},
        {QStringLiteral("New Zealand Standard Time"), QStringLiteral("Pacific/Auckland")},
        {QStringLiteral("Eastern Standard Time"), QStringLiteral("America/New_York")},
        {QStringLiteral("Central Standard Time"), QStringLiteral("America/Chicago")},
        {QStringLiteral("Mountain Standard Time"), QStringLiteral("America/Denver")},
        {QStringLiteral("Pacific Standard Time"), QStringLiteral("America/Los_Angeles")},
        {QStringLiteral("Alaskan Standard Time"), QStringLiteral("America/Anchorage")},
        {QStringLiteral("Hawaiian Standard Time"), QStringLiteral("Pacific/Honolulu")},
        {QStringLiteral("E. South America Standard Time"), QStringLiteral("America/Sao_Paulo")},
        {QStringLiteral("South Africa Standard Time"), QStringLiteral("Africa/Johannesburg")},
    };
    const QString iana = windows.value(name);
    return iana.isEmpty() ? QTimeZone() : QTimeZone(iana.toUtf8());
}

DateTimeValue parseDateTime(const Property& prop) {
    DateTimeValue out;
    const QString v = prop.value.trimmed();
    const QString valueParam = prop.params.value(QStringLiteral("VALUE"))
                                   .trimmed().toUpper();
    const QString tzid = prop.params.value(QStringLiteral("TZID"));
    const auto allDigits = [](const QString& t) {
        for (const QChar c : t)
            if (!c.isDigit()) return false;
        return !t.isEmpty();
    };
    // Exact grammar only (batch613): a prefix parse silently read
    // "20261225T090000+0530" as floating local 09:00 (wrong by the
    // offset, then sync rewrote it that way), "VALUE=DATE" with a
    // date-time dropped the time into an all-day event, and any
    // trailing junk after the seconds was ignored. A value this
    // app cannot read exactly is invalid -- the component is
    // counted broken/skipped, never shown at an invented time.
    if (valueParam == QStringLiteral("DATE")
        || (valueParam.isEmpty() && v.size() == 8)) {
        if (v.size() != 8 || !allDigits(v) || !tzid.isEmpty())
            return out;
        out.date = QDate::fromString(v, QStringLiteral("yyyyMMdd"));
        out.isDate = true;
        out.valid = out.date.isValid();
        return out;
    }
    if (!valueParam.isEmpty()
        && valueParam != QStringLiteral("DATE-TIME"))
        return out;
    // YYYYMMDDTHHMMSS, then exactly one of: nothing (floating or
    // TZID wall time), Z (UTC), or a numeric offset +-HHMM /
    // +-HH:MM some producers emit instead of Z/TZID. Z/offset
    // together with TZID is contradictory, never guessed.
    if (v.size() < 15 || v[8] != QLatin1Char('T')
        || !allDigits(v.left(8)) || !allDigits(v.mid(9, 6)))
        return out;
    const QDate date = QDate::fromString(v.left(8),
                                         QStringLiteral("yyyyMMdd"));
    const QTime time = QTime::fromString(v.mid(9, 6),
                                         QStringLiteral("HHmmss"));
    if (!date.isValid() || !time.isValid()) return out;
    const QString suffix = v.mid(15);
    out.valid = true;
    if (suffix.isEmpty()) {
        out.tzid = tzid;
        const QTimeZone zone = resolveTimeZone(out.tzid);
        if (zone.isValid()) {
            // A named-zone wall time is an instant: show it in
            // local time (DST rules of that zone included), keep
            // the name so export/sync round-trips the original.
            const QDateTime local =
                QDateTime(date, time, zone).toLocalTime();
            out.date = local.date();
            out.time = local.time();
        } else {
            // Unknown zone name: wall time kept as-is, name
            // preserved -- labelled, never silently converted.
            out.date = date;
            out.time = time;
        }
        return out;
    }
    if (!tzid.isEmpty()) return DateTimeValue();
    int offsetSeconds = 0;
    if (suffix.size() == 1 && suffix[0].toUpper() == QLatin1Char('Z')) {
        offsetSeconds = 0;
    } else if ((suffix.size() == 5 || suffix.size() == 6)
               && (suffix[0] == QLatin1Char('+')
                   || suffix[0] == QLatin1Char('-'))) {
        const QString digits = suffix.size() == 6
            ? suffix.mid(1, 2) + suffix.mid(4, 2) : suffix.mid(1);
        if ((suffix.size() == 6 && suffix[3] != QLatin1Char(':'))
            || !allDigits(digits))
            return DateTimeValue();
        const int oh = digits.left(2).toInt();
        const int om = digits.mid(2).toInt();
        if (oh > 14 || om > 59 || (oh == 14 && om != 0))
            return DateTimeValue();
        offsetSeconds = (oh * 3600 + om * 60)
            * (suffix[0] == QLatin1Char('-') ? -1 : 1);
    } else {
        return DateTimeValue();
    }
    // Offset/Z form is an instant: local wall time for display,
    // tzid "UTC" so export/sync emits the same instant in Z form.
    const QDateTime local = QDateTime(date, time, Qt::UTC)
                                .addSecs(-offsetSeconds)
                                .toLocalTime();
    out.date = local.date();
    out.time = local.time();
    out.tzid = QStringLiteral("UTC");
    return out;
}

Property makeDateTime(const QString& name, const QDate& date,
                      const QTime& time, const QString& tzid) {
    Property p;
    p.name = name;
    if (!time.isValid()) {
        p.params[QStringLiteral("VALUE")] = QStringLiteral("DATE");
        p.value = date.toString(QStringLiteral("yyyyMMdd"));
    } else if (tzid == QStringLiteral("UTC")) {
        p.value = QDateTime(date, time, Qt::LocalTime).toUTC()
                      .toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    } else {
        if (!tzid.isEmpty()) p.params[QStringLiteral("TZID")] = tzid;
        const QTimeZone zone = resolveTimeZone(tzid);
        // Inverse of parseDateTime: the stored date/time is local
        // wall time; emit the named zone's wall time for the same
        // instant. Unknown zone: wall time unchanged (as parsed).
        const QDateTime shown = zone.isValid()
            ? QDateTime(date, time, Qt::LocalTime).toTimeZone(zone)
            : QDateTime(date, time);
        p.value = shown.toString(QStringLiteral("yyyyMMdd'T'HHmmss"));
    }
    return p;
}

QString calAddressEmail(const QString& value) {
    QString v = value.trimmed();
    if (v.startsWith(QStringLiteral("mailto:"), Qt::CaseInsensitive))
        v = v.mid(7);
    return v.trimmed().toLower();
}

} // namespace ICal
