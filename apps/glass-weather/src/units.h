#pragma once
#include <QString>
#include <optional>

// Display units, kept pure (no QObject/filesystem) so the harness
// in tests/ can exercise them directly, like
// placeorder/summary/maptiles. The backend stores every measurement
// metric (wind km/h, pressure hPa, precipitation mm, visibility km,
// elevation m; see backend.cpp) and persists the chosen units in
// places.json; this module only converts/formats.
//
// These are independent of the °C/°F toggle: a user in a metric
// country may still read wind in knots or pressure in inHg (and a
// °F user may keep km/h). Before this, wind was chained to the
// temperature toggle (mph iff °F) and pressure was always hPa.
// Migration keeps that old behaviour as the starting point — see
// defaultWindUnit() — after which the choice is the user's own and
// temperature toggles never move it again.
namespace weatherunits {

enum class WindUnit { Kmh, Mph, Ms, Knots };
enum class PressureUnit { Hpa, InHg, MmHg };
// Precipitation (rain/snow amounts) and distance (visibility, with
// elevation in m/ft following it). These were metric-only even for
// °F users, so unlike wind there is no chained behaviour to migrate
// from: a store without them starts metric (Mm/Km) for everyone.
enum class PrecipUnit { Mm, Inch };
enum class DistanceUnit { Km, Mi };

// Canonical persisted strings ("kmh"/"mph"/"ms"/"kn",
// "hpa"/"inhg"/"mmhg"). Parsing also accepts the human labels and
// common aliases ("km/h", "m/s", "knots", "inHg", "mb", …),
// case/space-insensitively; anything else is nullopt so a corrupt or
// hand-edited places.json can never invent a unit.
QString windUnitToString(WindUnit unit);
QString pressureUnitToString(PressureUnit unit);
QString precipUnitToString(PrecipUnit unit);
QString distanceUnitToString(DistanceUnit unit);
std::optional<WindUnit> parseWindUnit(const QString& text);
std::optional<PressureUnit> parsePressureUnit(const QString& text);
std::optional<PrecipUnit> parsePrecipUnit(const QString& text);
std::optional<DistanceUnit> parseDistanceUnit(const QString& text);

// Unit labels as shown in the UI ("km/h", "mph", "m/s", "kn";
// "hPa", "inHg", "mmHg").
QString windUnitLabel(WindUnit unit);
QString pressureUnitLabel(PressureUnit unit);
QString precipUnitLabel(PrecipUnit unit);
QString distanceUnitLabel(DistanceUnit unit);
QString elevationUnitLabel(DistanceUnit unit);

// Pre-units behaviour, used only when places.json has no stored
// wind unit yet: mph for °F users, km/h otherwise.
WindUnit defaultWindUnit(bool fahrenheit);

// Exact-factor conversions from the stored metric values
// (1 mile = 1.609344 km, 1 knot = 1.852 km/h, 1 inHg =
// 33.8638866667 hPa, 1 mmHg = 1013.25/760 hPa).
double convertWind(double kmh, WindUnit unit);
double convertPressure(double hpa, PressureUnit unit);
// 1 inch = 25.4 mm exactly; 1 mile = 1.609344 km; 1 ft = 0.3048 m.
double convertPrecip(double mm, PrecipUnit unit);
double convertDistance(double km, DistanceUnit unit);
double convertElevation(double metres, DistanceUnit unit);

// "14 km/h" / "9 mph" / "3.9 m/s" / "8 kn" — m/s keeps one decimal
// (integer m/s would hide most day-to-day variation), the rest
// round like the old QML wind() helper did. A non-finite,
// negative or physically impossible speed is not a measurement:
// "—", never a fake number (same ceiling rule in every
// formatter below; see units.cpp).
QString formatWind(double kmh, WindUnit unit);
// "1013 hPa" / "29.92 inHg" / "760 mmHg" — inHg keeps two decimals
// (its whole weather range spans ~1.5), the rest round. A
// non-finite or physically impossible pressure is "—".
QString formatPressure(double hpa, PressureUnit unit);
// "2.5 mm" / "0.10 in" — inches keep two decimals (one decimal
// would round most hourly rain to 0.0), mm one, like the old UI.
// Non-finite or negative is "—".
QString formatPrecip(double mm, PrecipUnit unit);
// Snowfall is stored in cm; shown in cm, or inches with the precip
// choice ("15 cm" / "5.9 in"). Non-finite or negative is "—".
QString formatSnow(double cm, PrecipUnit unit);
// "10.0 km" / "6.2 mi", one decimal like the old UI. The backend's
// -1 "not reported" sentinel (and any negative) is "—".
QString formatVisibility(double km, DistanceUnit unit);
// "560 m" / "1837 ft", rounded like the old UI (no thousands
// separator, matching the other formatters). Below-sea-level
// places keep their sign; only non-finite is "—".
QString formatElevation(double metres, DistanceUnit unit);

} // namespace weatherunits
