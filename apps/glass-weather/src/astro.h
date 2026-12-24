#pragma once
#include <QDate>
#include <QString>

// Pure astronomy for the place-local day: sun/moon positions from
// the standard low-precision algorithms (NOAA solar calculator
// series for the sun, Meeus truncated series for the moon), good
// to about a minute for rise/set times at temperate latitudes.
// Nothing is fetched and nothing is invented: where the sun or
// moon does not cross the horizon that day (polar day/night, a
// moon that stays up or stays down) the result says so instead of
// fabricating a time. All clock strings are place-local "HH:mm"
// for the given UTC offset; the UI labels them computed/approx.
namespace weatherastro {

struct SunDay {
    bool valid = false;
    QString sunrise, sunset;       // alt -0.833 deg crossings
    QString civilDawn, civilDusk;  // alt -6 deg
    QString nauticalDawn, nauticalDusk;   // alt -12 deg
    QString astroDawn, astroDusk;         // alt -18 deg
    // Golden hour: sun alt -4..+6 deg; blue hour: -6..-4 deg.
    // A range is only filled when both crossings happen on
    // that side of solar noon; an evening range may end after
    // local midnight (clock wraps, e.g. "23:44-00:42" with an
    // en dash), as may a dusk clock at high latitudes.
    QString goldenMorning, goldenEvening; // "06:12–07:05"
    QString blueMorning, blueEvening;
    QString solarNoon;             // highest sun, place-local
    int daylightMinutes = -1;      // minutes alt > -0.833 that day
    double minAltitude = 0.0, maxAltitude = 0.0; // degrees
    // "", "polar-day" (sun never sets) or "polar-night" (sun
    // never rises; twilight may still occur and is reported).
    QString polar;
    // When the night never gets fully dark: "Civil twilight all
    // night" / "Nautical twilight all night" / "Astronomical
    // twilight all night"; "" when true darkness occurs (or in
    // polar day, where polar already says it).
    QString nightKind;
};

struct MoonPhase {
    QString name;          // "Waxing Gibbous" etc.
    double illumination = 0.0; // 0..1 fraction of disc lit
    double ageDays = 0.0;      // days since new moon (mean)
    double elongationDeg = 0.0; // moon-sun ecliptic longitude diff
    double distanceKm = 0.0;    // approximate centre distance
};

struct MoonDay {
    bool valid = false;
    MoonPhase phase;       // at place-local noon
    QString moonrise, moonset; // "" when it does not happen today
    bool alwaysUp = false, alwaysDown = false;
    // Approximate dates (mean synodic month from the computed
    // age), "yyyy-MM-dd"; labelled approximate in the UI.
    QString nextFullMoon, nextNewMoon;
};

// Sun/moon altitude in degrees at an epoch instant (for tests and
// the crossing search). Invalid coordinates give NaN.
double sunAltitudeDeg(qint64 epochSecs, double lat, double lon);
double moonAltitudeDeg(qint64 epochSecs, double lat, double lon);
MoonPhase moonPhaseAt(qint64 epochSecs);

SunDay sunDay(const QDate& localDate, double lat, double lon,
              int utcOffsetSecs);
MoonDay moonDay(const QDate& localDate, double lat, double lon,
                int utcOffsetSecs);

} // namespace weatherastro
