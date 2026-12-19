#pragma once
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// Minimal, honest RFC 5545 reader/writer for the components this app
// syncs: VEVENT and VTODO (subcomponents such as VALARM and unknown
// properties are carried through verbatim at this layer so a
// round-trip never silently drops server data; the backend models
// one DISPLAY VALARM as the event's alertMinutes).
// This is not a general iCalendar library: VTIMEZONE definitions are
// preserved as raw blocks, TZID values are kept as names, and UTC
// ("Z") values convert to/from local wall time in the backend.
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

// Date/time values. `kind`: date (VALUE=DATE), utc (…Z), tzid
// (TZID= param), floating. Wall time is returned as-is except for
// utc, which is converted to local time; `tzid` reports "UTC" then.
struct DateTimeValue {
    bool valid = false;
    bool isDate = false;
    QDate date;
    QTime time;      // invalid when isDate
    QString tzid;    // "", "UTC", or an IANA-ish name from TZID=
};
DateTimeValue parseDateTime(const Property& prop);
// Inverse of parseDateTime for a local wall date/time. tzid "UTC"
// converts local -> UTC and emits the Z form; a named tzid emits
// TZID= with the wall time unchanged; "" emits floating (or DATE
// when time is invalid).
Property makeDateTime(const QString& name, const QDate& date,
                      const QTime& time, const QString& tzid);

// "mailto:a@b" / "MAILTO:a@b" -> "a@b" (lower-cased); other values
// returned trimmed as-is.
QString calAddressEmail(const QString& value);

} // namespace ICal
