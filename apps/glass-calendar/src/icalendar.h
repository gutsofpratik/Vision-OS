#pragma once
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QTimeZone>

// Minimal, honest RFC 5545 reader/writer for the components this app
// syncs: VEVENT and VTODO (subcomponents such as VALARM and unknown
// properties are carried through verbatim at this layer so a
// round-trip never silently drops server data; the backend models
// one DISPLAY VALARM as the event's alertMinutes).
// This is not a general iCalendar library: VTIMEZONE definitions are
// preserved as raw blocks, and date/times convert to/from local wall
// time -- UTC ("Z") values and TZID values naming a resolvable zone
// (IANA via Qt tzdata, plus common Windows names Outlook writes).
// An unresolvable TZID keeps its wall time and name verbatim.
namespace ICal {

struct Property {
    QString name;                    // upper-case, e.g. DTSTART
    QMap<QString, QString> params;   // upper-case keys, unquoted values
    QString value;                   // raw (still escaped) value
};

struct Component {
    QString type;                    // VEVENT | VTODO
    QList<Property> props;           // in file order, subcomponents excluded
    QStringList rawSubcomponents;    // verbatim blocks, e.g. VALARM

    const Property* first(const QString& name) const;
    QList<const Property*> all(const QString& name) const;
    QString value(const QString& name) const; // "" when absent
    void set(const QString& name, const QString& value,
             const QMap<QString, QString>& params = {});
    void removeAll(const QString& name);
};

struct Calendar {
    QList<Component> components;     // VEVENT / VTODO only
    QStringList rawTimezones;        // verbatim VTIMEZONE blocks
    QString prodId;
};

// Parses one VCALENDAR object. Returns false with a named error for
// input that is not a calendar at all; individual broken components
// are skipped and counted in `skipped` when given.
bool parse(const QString& text, Calendar& out, QString& error,
           int* skipped = nullptr);

// Serializes with CRLF line endings and 75-octet folding (RFC 5545
// §3.1). Property values must already be escaped by the caller where
// they are TEXT (see escapeText).
QString serialize(const Calendar& cal);

QString escapeText(const QString& text);
QString unescapeText(const QString& text);

// Date/time values: date (VALUE=DATE), utc (…Z), tzid (TZID=
// param), floating. UTC and resolvable-TZID values are converted to
// local wall time (`tzid` reports "UTC" for the Z form, else the
// original name); floating and unknown-TZID wall times are as-is.
struct DateTimeValue {
    bool valid = false;
    bool isDate = false;
    QDate date;
    QTime time;      // invalid when isDate
    QString tzid;    // "", "UTC", or an IANA-ish name from TZID=
};
DateTimeValue parseDateTime(const Property& prop);
// Resolve a TZID name to a real zone: IANA names via Qt tzdata
// (a leading "/" is stripped) plus the common Windows zone names
// Outlook writes. Invalid QTimeZone for "" and for names nothing
// recognises -- callers keep such wall times verbatim, never guess.
QTimeZone resolveTimeZone(const QString& tzid);
// Inverse of parseDateTime for a local wall date/time. tzid "UTC"
// converts local -> UTC and emits the Z form; a resolvable named
// tzid emits TZID= with that zone's wall time for the same instant;
// an unknown tzid emits TZID= with the wall time unchanged; ""
// emits floating (or DATE when time is invalid).
Property makeDateTime(const QString& name, const QDate& date,
                      const QTime& time, const QString& tzid);

// "mailto:a@b" / "MAILTO:a@b" -> "a@b" (lower-cased); other values
// returned trimmed as-is.
QString calAddressEmail(const QString& value);

} // namespace ICal
