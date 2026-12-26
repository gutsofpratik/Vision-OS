#pragma once
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// World-clock row rules, pure and testable at a fixed instant:
// the backend owns persistence/search, this owns what a zone
// row says. Beyond city/time/day/offset/diff, a row now
// carries the zone abbreviation in force (EST vs EDT), whether
// daylight saving is in effect, and the next clock change
// ("Clocks go forward 1h · Sun 8 Mar") from the real tz
// database transition -- a fixed-offset zone (Asia/Kolkata,
// UTC) honestly reports no next change instead of inventing
// one. Nothing here reads the wall clock; callers pass "now".
namespace WorldClock {

// "America/Argentina/Buenos_Aires" -> city "Buenos Aires",
// region "Argentina"; "UTC" -> city "UTC", region "".
void splitZone(const QString& id, QString& city, QString& region);

// Search-normal form for city lookup (batch743): tz-database
// ids are ASCII-ised ("Sao_Paulo", "Zurich", "Ndjamena"), but
// people type the real spelling ("São Paulo", "Zürich",
// "N'Djamena") or a hyphen ("New-York"). Folding both the
// query and the candidate through this key -- case-folded,
// accents stripped, separators (_/-/slash) as single spaces,
// apostrophes dropped -- makes the typed spelling find the
// zone. Search only: display names are never rewritten.
QString searchKey(const QString& text);

// One display row for a valid zone id at utcNow, with the
// day/diff computed against localNow (the viewer's zone).
// {id, city, region, time "HH:mm", day, offset "+05:30",
//  diff, abbrev, dst, nextChange, added}
QVariantMap row(const QString& id, const QDateTime& utcNow,
                const QDateTime& localNow, bool added);

// Meeting-time conversion: one wall time in a source zone,
// stated in every zone of zoneIds (order kept, duplicates and
// invalid ids dropped). Pure: the caller supplies the date,
// time and zones; nothing reads the wall clock. Returns
// {ok, error, note, rows:[{id, city, region, time "HH:mm",
// date "ddd d MMM", dayShift, dayLabel, abbrev, dst, offset,
// source}]} where dayShift counts calendar days from the
// source date. A wall time that never occurs in the source
// zone (spring-forward gap) is refused with the reason, never
// silently shifted; one that occurs twice (fall-back overlap)
// converts the first occurrence and says so in note.
QVariantMap meetingTimes(const QStringList& zoneIds,
                         const QString& sourceId,
                         const QDate& date, const QTime& time);

} // namespace WorldClock
