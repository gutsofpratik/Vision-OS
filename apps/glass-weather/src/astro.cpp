#include "astro.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

namespace weatherastro {
namespace {

constexpr double kDeg = M_PI / 180.0;
constexpr double kSynodic = 29.53058867;

bool validCoords(double lat, double lon) {
    return std::isfinite(lat) && std::isfinite(lon) && lat >= -90.0
        && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;
}
double norm360(double d) {
    d = std::fmod(d, 360.0);
    return d < 0.0 ? d + 360.0 : d;
}
double julianDay(double epochSecs) {
    return epochSecs / 86400.0 + 2440587.5;
}

// Equatorial position; ecliptic longitude kept for moon phase.
struct BodyPos {
    double raDeg, decDeg, eclipticLonDeg, distanceKm;
};

// NOAA solar position (fractional-year series as published in the
// NOAA solar calculator spreadsheet).
BodyPos sunPos(double epochSecs) {
    const double t = (julianDay(epochSecs) - 2451545.0) / 36525.0;
    const double l0 = norm360(280.46646
                              + t * (36000.76983 + 0.0003032 * t));
    const double m = 357.52911 + t * (35999.05029 - 0.0001537 * t);
    const double mr = m * kDeg;
    const double centre =
        (1.914602 - t * (0.004817 + 0.000014 * t)) * std::sin(mr)
        + (0.019993 - 0.000101 * t) * std::sin(2 * mr)
        + 0.000289 * std::sin(3 * mr);
    const double omega = 125.04 - 1934.136 * t;
    const double lambda = l0 + centre - 0.00569
        - 0.00478 * std::sin(omega * kDeg);
    const double eps0 = 23.0
        + (26.0 + (21.448 - t * (46.815 + t * (0.00059 - t * 0.001813)))
                       / 60.0)
              / 60.0;
    const double eps = (eps0 + 0.00256 * std::cos(omega * kDeg)) * kDeg;
    const double lamR = lambda * kDeg;
    BodyPos p;
    p.raDeg = norm360(std::atan2(std::cos(eps) * std::sin(lamR),
                                 std::cos(lamR))
                      / kDeg);
    p.decDeg = std::asin(std::sin(eps) * std::sin(lamR)) / kDeg;
    p.eclipticLonDeg = norm360(lambda);
    p.distanceKm = 149597870.7;
    return p;
}

// Meeus truncated lunar series (the terms that matter at minute
// precision for rise/set and phase).
BodyPos moonPos(double epochSecs) {
    const double d = julianDay(epochSecs) - 2451545.0;
    const double l = norm360(218.316 + 13.176396 * d);
    const double m = norm360(134.963 + 13.064993 * d);
    const double f = norm360(93.272 + 13.229350 * d);
    const double lon = l + 6.289 * std::sin(m * kDeg);
    const double lat = 5.128 * std::sin(f * kDeg);
    const double eps = 23.4397 * kDeg;
    const double lonR = lon * kDeg, latR = lat * kDeg;
    BodyPos p;
    p.raDeg = norm360(
        std::atan2(std::sin(lonR) * std::cos(eps)
                       - std::tan(latR) * std::sin(eps),
                   std::cos(lonR))
        / kDeg);
    p.decDeg = std::asin(std::sin(latR) * std::cos(eps)
                         + std::cos(latR) * std::sin(eps)
                               * std::sin(lonR))
        / kDeg;
    p.eclipticLonDeg = norm360(lon);
    p.distanceKm = 385001.0 - 20905.0 * std::cos(m * kDeg);
    return p;
}

double gmstDeg(double epochSecs) {
    const double jd = julianDay(epochSecs);
    const double t = (jd - 2451545.0) / 36525.0;
    return norm360(280.46061837 + 360.98564736629 * (jd - 2451545.0)
                   + 0.000387933 * t * t);
}

double altitudeDeg(double epochSecs, double lat, double lon,
                   const BodyPos& p) {
    double hourAngle = norm360(gmstDeg(epochSecs) + lon - p.raDeg);
    if (hourAngle > 180.0) hourAngle -= 360.0;
    const double s = std::sin(lat * kDeg) * std::sin(p.decDeg * kDeg)
        + std::cos(lat * kDeg) * std::cos(p.decDeg * kDeg)
              * std::cos(hourAngle * kDeg);
    return std::asin(std::clamp(s, -1.0, 1.0)) / kDeg;
}

// Epoch of place-local midnight starting localDate.
qint64 localMidnightEpoch(const QDate& date, int utcOffsetSecs) {
    const qint64 days = QDate(1970, 1, 1).daysTo(date);
    return days * 86400 - utcOffsetSecs;
}

QString clockOf(double minutes) {
    int m = int(std::lround(minutes)) % 1440;
    if (m < 0) m += 1440;
    return QStringLiteral("%1:%2")
        .arg(m / 60, 2, 10, QLatin1Char('0'))
        .arg(m % 60, 2, 10, QLatin1Char('0'));
}

struct Crossing {
    double minute; // place-local minutes since midnight
    bool rising;
};

// All crossings of `thresholdDeg` between `fromMinute` and
// `toMinute` (place-local minutes since midnight; may reach
// into the neighbouring calendar days), found by 5-minute
// sampling + bisection (altitude is smooth at this scale; a
// grazing polar crossing can still be missed, which the polar
// classification then describes honestly).
std::vector<Crossing> crossings(
    qint64 midnight, double lat, double lon, double thresholdDeg,
    const std::function<BodyPos(double)>& pos,
    double fromMinute = 0.0, double toMinute = 1440.0) {
    auto altAt = [&](double minute) {
        const double epoch = double(midnight) + minute * 60.0;
        return altitudeDeg(epoch, lat, lon, pos(epoch))
            - thresholdDeg;
    };
    std::vector<Crossing> out;
    double prevMinute = fromMinute, prevAlt = altAt(fromMinute);
    for (double m = fromMinute + 5; m <= toMinute; m += 5) {
        const double alt = altAt(m);
        if ((prevAlt < 0.0 && alt >= 0.0)
            || (prevAlt >= 0.0 && alt < 0.0)) {
            double lo = prevMinute, hi = m;
            for (int i = 0; i < 40; ++i) {
                const double mid = (lo + hi) / 2.0;
                if ((altAt(mid) < 0.0) == (prevAlt < 0.0))
                    lo = mid;
                else
                    hi = mid;
            }
            out.push_back({(lo + hi) / 2.0, alt > prevAlt});
        }
        prevMinute = m;
        prevAlt = alt;
    }
    return out;
}

// First rising / last setting clock for a threshold, each only
// when that crossing actually happens today (moonrise/moonset:
// the calendar day is the convention there).
void riseSet(qint64 midnight, double lat, double lon, double thr,
             const std::function<BodyPos(double)>& pos,
             QString& rise, QString& set) {
    for (const Crossing& c : crossings(midnight, lat, lon, thr, pos)) {
        if (c.rising && rise.isEmpty()) rise = clockOf(c.minute);
        if (!c.rising) set = clockOf(c.minute); // keep the last
    }
}

// Sun rise/set paired to this day's solar noon (batch368): the
// last rising crossing in the 12 h before solar noon and the
// first setting crossing in the 12 h after it. At high
// latitudes the evening crossing can fall after local midnight
// (Helsinki civil dusk ~00:42 at solstice, Anchorage golden
// hour ending after midnight); a calendar-day search dropped
// those evenings entirely or paired the dawn with the previous
// evening's dusk. The clock string wraps past midnight.
void riseSetSun(qint64 midnight, double lat, double lon, double thr,
                double noonMinute,
                const std::function<BodyPos(double)>& pos,
                QString& rise, QString& set) {
    for (const Crossing& c :
         crossings(midnight, lat, lon, thr, pos,
                   noonMinute - 720.0, noonMinute))
        if (c.rising) rise = clockOf(c.minute); // keep the last
    for (const Crossing& c :
         crossings(midnight, lat, lon, thr, pos, noonMinute,
                   noonMinute + 720.0))
        if (!c.rising && set.isEmpty()) set = clockOf(c.minute);
}

// A morning range (rising through both thresholds) or evening
// range (setting through both), "" unless both crossings occur in
// the right order on the same side of local noon-ish. The split
// uses the day's solar-noon minute when known, else 12:00.
QString altRange(qint64 midnight, double lat, double lon,
                 double lowThr, double highThr, bool morning,
                 double noonMinute,
                 const std::function<BodyPos(double)>& pos) {
    // Search the 12 h on this side of solar noon, not the
    // calendar day (batch368): an evening range may end after
    // local midnight and a morning range may start before it.
    const double from = morning ? noonMinute - 720.0 : noonMinute;
    const double to = morning ? noonMinute : noonMinute + 720.0;
    std::optional<double> start, end;
    for (const Crossing& c :
         crossings(midnight, lat, lon, morning ? lowThr : highThr,
                   pos, from, to))
        if (c.rising == morning && (morning || !start))
            start = c.minute;
    for (const Crossing& c :
         crossings(midnight, lat, lon, morning ? highThr : lowThr,
                   pos, from, to))
        if (c.rising == morning && (morning || !end))
            end = c.minute;
    if (!start || !end || *end <= *start) return QString();
    return clockOf(*start) + QStringLiteral("–") + clockOf(*end);
}

} // namespace

double sunAltitudeDeg(qint64 epochSecs, double lat, double lon) {
    if (!validCoords(lat, lon))
        return std::numeric_limits<double>::quiet_NaN();
    return altitudeDeg(double(epochSecs), lat, lon,
                       sunPos(double(epochSecs)));
}
double moonAltitudeDeg(qint64 epochSecs, double lat, double lon) {
    if (!validCoords(lat, lon))
        return std::numeric_limits<double>::quiet_NaN();
    return altitudeDeg(double(epochSecs), lat, lon,
                       moonPos(double(epochSecs)));
}

MoonPhase moonPhaseAt(qint64 epochSecs) {
    const BodyPos sun = sunPos(double(epochSecs));
    const BodyPos moon = moonPos(double(epochSecs));
    MoonPhase p;
    p.elongationDeg =
        norm360(moon.eclipticLonDeg - sun.eclipticLonDeg);
    p.illumination =
        (1.0 - std::cos(p.elongationDeg * kDeg)) / 2.0;
    p.ageDays = p.elongationDeg / 360.0 * kSynodic;
    p.distanceKm = moon.distanceKm;
    static const char* names[] = {
        "New Moon", "Waxing Crescent", "First Quarter",
        "Waxing Gibbous", "Full Moon", "Waning Gibbous",
        "Last Quarter", "Waning Crescent"};
    p.name = QString::fromLatin1(
        names[int(p.elongationDeg / 45.0 + 0.5) % 8]);
    return p;
}

SunDay sunDay(const QDate& localDate, double lat, double lon,
              int utcOffsetSecs) {
    SunDay out;
    if (!localDate.isValid() || !validCoords(lat, lon)
        || utcOffsetSecs < -14 * 3600 || utcOffsetSecs > 14 * 3600)
        return out;
    out.valid = true;
    const qint64 midnight = localMidnightEpoch(localDate, utcOffsetSecs);
    auto pos = [](double epoch) { return sunPos(epoch); };

    // Minute sampling for altitude extremes, daylight count and
    // solar noon (the minute of highest sun).
    double noonMinute = 720.0;
    out.minAltitude = 90.0;
    out.maxAltitude = -90.0;
    int daylight = 0;
    for (int m = 0; m < 1440; ++m) {
        const double epoch = double(midnight) + m * 60.0;
        const double alt = altitudeDeg(epoch, lat, lon, sunPos(epoch));
        out.minAltitude = std::min(out.minAltitude, alt);
        if (alt > out.maxAltitude) {
            out.maxAltitude = alt;
            noonMinute = m;
        }
        if (alt > -0.833) ++daylight;
    }
    out.daylightMinutes = daylight;
    out.solarNoon = clockOf(noonMinute);
    if (out.minAltitude > -0.833)
        out.polar = QStringLiteral("polar-day");
    else if (out.maxAltitude < -0.833)
        out.polar = QStringLiteral("polar-night");
    if (out.polar != QStringLiteral("polar-day")) {
        if (out.minAltitude > -6.0)
            out.nightKind = QStringLiteral("Civil twilight all night");
        else if (out.minAltitude > -12.0)
            out.nightKind =
                QStringLiteral("Nautical twilight all night");
        else if (out.minAltitude > -18.0)
            out.nightKind =
                QStringLiteral("Astronomical twilight all night");
    }
    riseSetSun(midnight, lat, lon, -0.833, noonMinute, pos,
               out.sunrise, out.sunset);
    riseSetSun(midnight, lat, lon, -6.0, noonMinute, pos,
               out.civilDawn, out.civilDusk);
    riseSetSun(midnight, lat, lon, -12.0, noonMinute, pos,
               out.nauticalDawn, out.nauticalDusk);
    riseSetSun(midnight, lat, lon, -18.0, noonMinute, pos,
               out.astroDawn, out.astroDusk);
    out.goldenMorning =
        altRange(midnight, lat, lon, -4.0, 6.0, true, noonMinute, pos);
    out.goldenEvening = altRange(midnight, lat, lon, -4.0, 6.0,
                                 false, noonMinute, pos);
    out.blueMorning =
        altRange(midnight, lat, lon, -6.0, -4.0, true, noonMinute, pos);
    out.blueEvening = altRange(midnight, lat, lon, -6.0, -4.0,
                               false, noonMinute, pos);
    return out;
}

MoonDay moonDay(const QDate& localDate, double lat, double lon,
                int utcOffsetSecs) {
    MoonDay out;
    if (!localDate.isValid() || !validCoords(lat, lon)
        || utcOffsetSecs < -14 * 3600 || utcOffsetSecs > 14 * 3600)
        return out;
    out.valid = true;
    const qint64 midnight = localMidnightEpoch(localDate, utcOffsetSecs);
    out.phase = moonPhaseAt(midnight + 12 * 3600);
    auto pos = [](double epoch) { return moonPos(epoch); };
    // Moonrise/set: centre altitude -0.3 deg approximates the
    // upper limb clearing the horizon after parallax/refraction.
    riseSet(midnight, lat, lon, -0.3, pos, out.moonrise, out.moonset);
    if (out.moonrise.isEmpty() && out.moonset.isEmpty()) {
        double minAlt = 90.0, maxAlt = -90.0;
        for (int m = 0; m < 1440; m += 10) {
            const double epoch = double(midnight) + m * 60.0;
            const double alt =
                altitudeDeg(epoch, lat, lon, moonPos(epoch));
            minAlt = std::min(minAlt, alt);
            maxAlt = std::max(maxAlt, alt);
        }
        out.alwaysUp = minAlt > -0.3;
        out.alwaysDown = maxAlt < -0.3;
    }
    const double age = out.phase.ageDays;
    double toFull = std::fmod(kSynodic / 2.0 - age + kSynodic,
                              kSynodic);
    double toNew = std::fmod(kSynodic - age, kSynodic);
    out.nextFullMoon = localDate.addDays(int(std::lround(toFull)))
                           .toString(QStringLiteral("yyyy-MM-dd"));
    out.nextNewMoon = localDate.addDays(int(std::lround(toNew)))
                          .toString(QStringLiteral("yyyy-MM-dd"));
    return out;
}

} // namespace weatherastro
