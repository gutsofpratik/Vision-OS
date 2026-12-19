#pragma once
#include <QDateTime>
#include <QString>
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

// One display row for a valid zone id at utcNow, with the
// day/diff computed against localNow (the viewer's zone).
// {id, city, region, time "HH:mm", day, offset "+05:30",
//  diff, abbrev, dst, nextChange, added}
QVariantMap row(const QString& id, const QDateTime& utcNow,
                const QDateTime& localNow, bool added);

} // namespace WorldClock
