// Harness for src/units.* — display units are independent of
// the °C/°F toggle, conversions use exact factors, formatting keeps
// the old UI rounding, and a corrupt stored unit or a missing
// measurement can never turn into an invented number.
#include "units.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>
#include <limits>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static void checkEq(const QString& got, const QString& want,
                    const char* what) {
    checks++;
    if (got != want) {
        failures++;
        std::printf("FAIL: %s\n  got:  %s\n  want: %s\n", what,
                    qPrintable(got), qPrintable(want));
    }
}
static bool near(double a, double b, double eps = 1e-9) {
    return std::abs(a - b) <= eps;
}

using namespace weatherunits;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Canonical persisted strings round-trip through the parser.
    for (WindUnit u : {WindUnit::Kmh, WindUnit::Mph, WindUnit::Ms,
                       WindUnit::Knots})
        check(parseWindUnit(windUnitToString(u)) == u,
              "wind unit string round-trips");
    for (PressureUnit u : {PressureUnit::Hpa, PressureUnit::InHg,
                           PressureUnit::MmHg})
        check(parsePressureUnit(pressureUnitToString(u)) == u,
              "pressure unit string round-trips");
    checkEq(windUnitToString(WindUnit::Kmh), QStringLiteral("kmh"),
            "canonical kmh");
    checkEq(pressureUnitToString(PressureUnit::InHg),
            QStringLiteral("inhg"), "canonical inhg");

    // Human labels / aliases parse, case- and space-insensitively.
    check(parseWindUnit(QStringLiteral(" km/h ")) == WindUnit::Kmh,
          "km/h alias");
    check(parseWindUnit(QStringLiteral("KPH")) == WindUnit::Kmh,
          "kph alias");
    check(parseWindUnit(QStringLiteral("MPH")) == WindUnit::Mph,
          "MPH upper");
    check(parseWindUnit(QStringLiteral("m / s")) == WindUnit::Ms,
          "m / s spaced");
    check(parseWindUnit(QStringLiteral("Knots")) == WindUnit::Knots,
          "knots word");
    check(parseWindUnit(QStringLiteral("kt")) == WindUnit::Knots,
          "kt alias");
    check(parsePressureUnit(QStringLiteral("hPa")) == PressureUnit::Hpa,
          "hPa label");
    check(parsePressureUnit(QStringLiteral("mb")) == PressureUnit::Hpa,
          "millibar is hPa 1:1");
    check(parsePressureUnit(QStringLiteral(" inHg "))
              == PressureUnit::InHg,
          "inHg label");
    check(parsePressureUnit(QStringLiteral("mmHg"))
              == PressureUnit::MmHg,
          "mmHg label");

    // Garbage / empty / cross-family units are rejected, never
    // silently mapped onto some unit.
    check(!parseWindUnit(QString()).has_value(), "empty wind rejected");
    check(!parseWindUnit(QStringLiteral("furlongs")).has_value(),
          "unknown wind rejected");
    check(!parseWindUnit(QStringLiteral("hpa")).has_value(),
          "pressure unit is not a wind unit");
    check(!parsePressureUnit(QString()).has_value(),
          "empty pressure rejected");
    check(!parsePressureUnit(QStringLiteral("psi")).has_value(),
          "unknown pressure rejected");
    check(!parsePressureUnit(QStringLiteral("mph")).has_value(),
          "wind unit is not a pressure unit");

    // Migration default = the old °F-chained behaviour.
    check(defaultWindUnit(false) == WindUnit::Kmh, "metric default kmh");
    check(defaultWindUnit(true) == WindUnit::Mph, "fahrenheit default mph");

    // Exact-factor conversions (identity points of each scale).
    check(near(convertWind(14.0, WindUnit::Kmh), 14.0), "kmh identity");
    check(near(convertWind(1.609344, WindUnit::Mph), 1.0), "mile exact");
    check(near(convertWind(3.6, WindUnit::Ms), 1.0), "m/s exact");
    check(near(convertWind(1.852, WindUnit::Knots), 1.0), "knot exact");
    check(near(convertWind(100.0, WindUnit::Mph), 62.1371192, 1e-6),
          "100 km/h in mph");
    check(near(convertPressure(1013.25, PressureUnit::Hpa), 1013.25),
          "hPa identity");
    check(near(convertPressure(1013.25, PressureUnit::MmHg), 760.0),
          "standard atmosphere is 760 mmHg");
    check(near(convertPressure(33.8638866667, PressureUnit::InHg), 1.0),
          "inHg exact");
    check(near(convertPressure(1013.25, PressureUnit::InHg), 29.9213,
               1e-3),
          "standard atmosphere in inHg");

    // Formatting: old UI rounding for km/h+mph, one decimal m/s,
    // integer knots; hPa/mmHg integer, inHg two decimals.
    checkEq(formatWind(14.0, WindUnit::Kmh), QStringLiteral("14 km/h"),
            "format kmh");
    checkEq(formatWind(14.0, WindUnit::Mph), QStringLiteral("9 mph"),
            "format mph matches old QML rounding");
    checkEq(formatWind(29.0, WindUnit::Mph), QStringLiteral("18 mph"),
            "gusts mph matches old QML rounding");
    checkEq(formatWind(14.0, WindUnit::Ms), QStringLiteral("3.9 m/s"),
            "format m/s one decimal");
    checkEq(formatWind(14.0, WindUnit::Knots), QStringLiteral("8 kn"),
            "format knots");
    checkEq(formatWind(0.0, WindUnit::Kmh), QStringLiteral("0 km/h"),
            "calm is a real zero, shown");
    checkEq(formatPressure(1013.25, PressureUnit::Hpa),
            QStringLiteral("1013 hPa"), "format hPa");
    checkEq(formatPressure(1013.25, PressureUnit::InHg),
            QStringLiteral("29.92 inHg"), "format inHg two decimals");
    checkEq(formatPressure(1013.25, PressureUnit::MmHg),
            QStringLiteral("760 mmHg"), "format mmHg");
    checkEq(formatPressure(980.0, PressureUnit::InHg),
            QStringLiteral("28.94 inHg"), "low pressure inHg");

    // Missing/invalid measurements are a dash, never a fake number.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    checkEq(formatWind(nan, WindUnit::Kmh), QStringLiteral("—"),
            "NaN wind is a dash");
    checkEq(formatWind(inf, WindUnit::Mph), QStringLiteral("—"),
            "inf wind is a dash");
    checkEq(formatWind(-3.0, WindUnit::Kmh), QStringLiteral("—"),
            "negative wind is a dash");
    checkEq(formatPressure(nan, PressureUnit::Hpa),
            QStringLiteral("—"), "NaN pressure is a dash");
    checkEq(formatPressure(0.0, PressureUnit::InHg),
            QStringLiteral("—"), "zero pressure is a dash");
    checkEq(formatPressure(-1013.0, PressureUnit::MmHg),
            QStringLiteral("—"), "negative pressure is a dash");

    // Labels are the UI spellings.
    checkEq(windUnitLabel(WindUnit::Ms), QStringLiteral("m/s"),
            "m/s label");
    checkEq(pressureUnitLabel(PressureUnit::MmHg),
            QStringLiteral("mmHg"), "mmHg label");


    // Precipitation / distance (were metric-only; start metric).
    for (PrecipUnit u : {PrecipUnit::Mm, PrecipUnit::Inch})
        check(parsePrecipUnit(precipUnitToString(u)) == u,
              "precip unit string round-trips");
    for (DistanceUnit u : {DistanceUnit::Km, DistanceUnit::Mi})
        check(parseDistanceUnit(distanceUnitToString(u)) == u,
              "distance unit string round-trips");
    checkEq(precipUnitToString(PrecipUnit::Inch),
            QStringLiteral("in"), "canonical in");
    checkEq(distanceUnitToString(DistanceUnit::Mi),
            QStringLiteral("mi"), "canonical mi");
    check(parsePrecipUnit(QStringLiteral(" Inches ")) == PrecipUnit::Inch,
          "inches alias");
    check(parsePrecipUnit(QStringLiteral("MM")) == PrecipUnit::Mm,
          "MM upper");
    check(parseDistanceUnit(QStringLiteral("Miles")) == DistanceUnit::Mi,
          "miles alias");
    check(!parsePrecipUnit(QStringLiteral("cm")),
          "cm is not a precip choice");
    check(!parseDistanceUnit(QStringLiteral("ft")),
          "ft alone is not a distance choice");
    check(!parsePrecipUnit(QString()), "empty precip rejected");
    check(!parseDistanceUnit(QStringLiteral("league")),
          "unknown distance rejected");
    check(near(convertPrecip(25.4, PrecipUnit::Inch), 1.0),
          "25.4 mm is one inch");
    check(near(convertDistance(1.609344, DistanceUnit::Mi), 1.0),
          "1.609344 km is one mile");
    check(near(convertElevation(0.3048, DistanceUnit::Mi), 1.0),
          "0.3048 m is one foot");
    check(near(convertPrecip(7.5, PrecipUnit::Mm), 7.5),
          "mm identity");
    checkEq(formatPrecip(2.54, PrecipUnit::Mm),
            QStringLiteral("2.5 mm"), "format mm one decimal");
    checkEq(formatPrecip(2.54, PrecipUnit::Inch),
            QStringLiteral("0.10 in"), "format inch two decimals");
    checkEq(formatPrecip(0.0, PrecipUnit::Inch),
            QStringLiteral("0.00 in"), "dry hour is a real zero");
    checkEq(formatSnow(15.0, PrecipUnit::Mm),
            QStringLiteral("15 cm"), "snow cm");
    checkEq(formatSnow(15.24, PrecipUnit::Inch),
            QStringLiteral("6.0 in"), "snow inches");
    checkEq(formatVisibility(10.0, DistanceUnit::Km),
            QStringLiteral("10.0 km"), "visibility km");
    checkEq(formatVisibility(16.09344, DistanceUnit::Mi),
            QStringLiteral("10.0 mi"), "visibility mi");
    checkEq(formatElevation(560.0, DistanceUnit::Km),
            QStringLiteral("560 m"), "elevation m");
    checkEq(formatElevation(560.0, DistanceUnit::Mi),
            QStringLiteral("1837 ft"), "elevation ft");
    checkEq(formatElevation(-86.0, DistanceUnit::Km),
            QStringLiteral("-86 m"), "below sea level keeps sign");
    checkEq(formatPrecip(nan, PrecipUnit::Mm), QStringLiteral("—"),
            "NaN precip is a dash");
    checkEq(formatPrecip(-1.0, PrecipUnit::Inch), QStringLiteral("—"),
            "negative precip is a dash");
    checkEq(formatSnow(inf, PrecipUnit::Mm), QStringLiteral("—"),
            "inf snow is a dash");
    checkEq(formatVisibility(-1.0, DistanceUnit::Km),
            QStringLiteral("—"), "visibility sentinel is a dash");
    checkEq(formatElevation(nan, DistanceUnit::Mi),
            QStringLiteral("—"), "NaN elevation is a dash");
    checkEq(elevationUnitLabel(DistanceUnit::Mi),
            QStringLiteral("ft"), "ft label");

    // A finite but absurd reading (drifted API/stored value past
    // INT_MAX) must never wrap through qRound into an invented
    // negative number; merged with batch448 ceilings it
    // is a dash (impossible value), never a fake number.
    checkEq(formatWind(3000000000.0, WindUnit::Kmh),
            QStringLiteral("—"),
            "huge wind does not wrap negative");
    checkEq(formatPressure(3000000000.0, PressureUnit::Hpa),
            QStringLiteral("—"),
            "huge pressure does not wrap negative");
    checkEq(formatSnow(3000000000.0, PrecipUnit::Mm),
            QStringLiteral("—"),
            "huge snow does not wrap negative");
    checkEq(formatElevation(3000000000.0, DistanceUnit::Km),
            QStringLiteral("—"),
            "huge elevation does not wrap negative");
    checkEq(formatElevation(-3000000000.0, DistanceUnit::Km),
            QStringLiteral("—"),
            "huge negative elevation keeps its value");
    checkEq(formatWind(14.5, WindUnit::Kmh),
            QStringLiteral("15 km/h"), "half still rounds up");

    // Finite but physically impossible (corrupt snapshot/API
    // field): a dash, never qRound overflow ("-2147483648") or
    // a 30-digit fake number. Real extremes still show.
    const double huge = 1e30;
    checkEq(formatWind(huge, WindUnit::Kmh), QStringLiteral("—"),
            "huge wind kmh is a dash");
    checkEq(formatWind(huge, WindUnit::Ms), QStringLiteral("—"),
            "huge wind m/s is a dash");
    checkEq(formatPressure(huge, PressureUnit::Hpa),
            QStringLiteral("—"), "huge pressure hPa is a dash");
    checkEq(formatPressure(huge, PressureUnit::InHg),
            QStringLiteral("—"), "huge pressure inHg is a dash");
    checkEq(formatPressure(1.0, PressureUnit::Hpa),
            QStringLiteral("—"), "near-vacuum pressure is a dash");
    checkEq(formatPrecip(huge, PrecipUnit::Mm), QStringLiteral("—"),
            "huge precip is a dash");
    checkEq(formatSnow(huge, PrecipUnit::Mm), QStringLiteral("—"),
            "huge snow is a dash");
    checkEq(formatVisibility(huge, DistanceUnit::Km),
            QStringLiteral("—"), "huge visibility is a dash");
    checkEq(formatElevation(huge, DistanceUnit::Km),
            QStringLiteral("—"), "huge elevation is a dash");
    checkEq(formatElevation(-huge, DistanceUnit::Mi),
            QStringLiteral("—"), "huge negative elevation is a dash");
    checkEq(formatWind(500.0, WindUnit::Kmh),
            QStringLiteral("500 km/h"), "record gust still shows");
    checkEq(formatElevation(8849.0, DistanceUnit::Mi),
            QStringLiteral("29032 ft"), "Everest still shows");
    checkEq(formatPressure(337.0, PressureUnit::Hpa),
            QStringLiteral("337 hPa"), "summit pressure still shows");


    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAILED" : "OK", checks, failures);
    return failures ? 1 : 0;
}
