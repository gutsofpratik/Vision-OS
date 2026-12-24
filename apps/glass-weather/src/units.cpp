#include "units.h"
#include <cmath>

namespace weatherunits {
namespace {

// Normalise for parsing: lowercase, drop spaces, so " inHg ",
// "KM/H" and "m / s" all land on their alias.
QString squash(const QString& text) {
    QString out;
    for (QChar c : text.trimmed().toLower())
        if (!c.isSpace()) out += c;
    return out;
}

// Integer display without qRound's int wrap: a finite reading
// past INT_MAX (drifted API/stored value) showed as -2147483648,
// an invented negative. Normal values keep qRound exactly.
QString formatRounded(double v) {
    if (std::abs(v) < 2147483647.0)
        return QString::number(qRound(v));
    return QString::number(v, 'f', 0);
}

} // namespace

QString windUnitToString(WindUnit unit) {
    switch (unit) {
    case WindUnit::Mph: return QStringLiteral("mph");
    case WindUnit::Ms: return QStringLiteral("ms");
    case WindUnit::Knots: return QStringLiteral("kn");
    case WindUnit::Kmh: break;
    }
    return QStringLiteral("kmh");
}
QString pressureUnitToString(PressureUnit unit) {
    switch (unit) {
    case PressureUnit::InHg: return QStringLiteral("inhg");
    case PressureUnit::MmHg: return QStringLiteral("mmhg");
    case PressureUnit::Hpa: break;
    }
    return QStringLiteral("hpa");
}

QString precipUnitToString(PrecipUnit unit) {
    return unit == PrecipUnit::Inch ? QStringLiteral("in")
                                    : QStringLiteral("mm");
}
QString distanceUnitToString(DistanceUnit unit) {
    return unit == DistanceUnit::Mi ? QStringLiteral("mi")
                                    : QStringLiteral("km");
}

std::optional<WindUnit> parseWindUnit(const QString& text) {
    const QString s = squash(text);
    if (s == QStringLiteral("kmh") || s == QStringLiteral("km/h")
        || s == QStringLiteral("kph"))
        return WindUnit::Kmh;
    if (s == QStringLiteral("mph")) return WindUnit::Mph;
    if (s == QStringLiteral("ms") || s == QStringLiteral("m/s"))
        return WindUnit::Ms;
    if (s == QStringLiteral("kn") || s == QStringLiteral("kt")
        || s == QStringLiteral("knot") || s == QStringLiteral("knots"))
        return WindUnit::Knots;
    return std::nullopt;
}
std::optional<PressureUnit> parsePressureUnit(const QString& text) {
    const QString s = squash(text);
    // Millibars are hectopascals 1:1, so an "mb" preference is hPa.
    if (s == QStringLiteral("hpa") || s == QStringLiteral("mb")
        || s == QStringLiteral("mbar"))
        return PressureUnit::Hpa;
    if (s == QStringLiteral("inhg")) return PressureUnit::InHg;
    if (s == QStringLiteral("mmhg")) return PressureUnit::MmHg;
    return std::nullopt;
}

std::optional<PrecipUnit> parsePrecipUnit(const QString& text) {
    const QString s = squash(text);
    if (s == QStringLiteral("mm")) return PrecipUnit::Mm;
    if (s == QStringLiteral("in") || s == QStringLiteral("inch")
        || s == QStringLiteral("inches"))
        return PrecipUnit::Inch;
    return std::nullopt;
}
std::optional<DistanceUnit> parseDistanceUnit(const QString& text) {
    const QString s = squash(text);
    if (s == QStringLiteral("km")) return DistanceUnit::Km;
    if (s == QStringLiteral("mi") || s == QStringLiteral("mile")
        || s == QStringLiteral("miles"))
        return DistanceUnit::Mi;
    return std::nullopt;
}

QString windUnitLabel(WindUnit unit) {
    switch (unit) {
    case WindUnit::Mph: return QStringLiteral("mph");
    case WindUnit::Ms: return QStringLiteral("m/s");
    case WindUnit::Knots: return QStringLiteral("kn");
    case WindUnit::Kmh: break;
    }
    return QStringLiteral("km/h");
}
QString pressureUnitLabel(PressureUnit unit) {
    switch (unit) {
    case PressureUnit::InHg: return QStringLiteral("inHg");
    case PressureUnit::MmHg: return QStringLiteral("mmHg");
    case PressureUnit::Hpa: break;
    }
    return QStringLiteral("hPa");
}

QString precipUnitLabel(PrecipUnit unit) {
    return unit == PrecipUnit::Inch ? QStringLiteral("in")
                                    : QStringLiteral("mm");
}
QString distanceUnitLabel(DistanceUnit unit) {
    return unit == DistanceUnit::Mi ? QStringLiteral("mi")
                                    : QStringLiteral("km");
}
QString elevationUnitLabel(DistanceUnit unit) {
    return unit == DistanceUnit::Mi ? QStringLiteral("ft")
                                    : QStringLiteral("m");
}

WindUnit defaultWindUnit(bool fahrenheit) {
    return fahrenheit ? WindUnit::Mph : WindUnit::Kmh;
}

double convertWind(double kmh, WindUnit unit) {
    switch (unit) {
    case WindUnit::Mph: return kmh / 1.609344;
    case WindUnit::Ms: return kmh / 3.6;
    case WindUnit::Knots: return kmh / 1.852;
    case WindUnit::Kmh: break;
    }
    return kmh;
}
double convertPressure(double hpa, PressureUnit unit) {
    switch (unit) {
    case PressureUnit::InHg: return hpa / 33.8638866667;
    case PressureUnit::MmHg: return hpa * 760.0 / 1013.25;
    case PressureUnit::Hpa: break;
    }
    return hpa;
}

double convertPrecip(double mm, PrecipUnit unit) {
    return unit == PrecipUnit::Inch ? mm / 25.4 : mm;
}
double convertDistance(double km, DistanceUnit unit) {
    return unit == DistanceUnit::Mi ? km / 1.609344 : km;
}
double convertElevation(double metres, DistanceUnit unit) {
    return unit == DistanceUnit::Mi ? metres / 0.3048 : metres;
}

// A finite value can still not be a measurement: a corrupt
// snapshot/API field of 1e30 used to reach qRound (out-of-range
// double->int, "-2147483648 km/h") or print a 30-digit number,
// breaking the "never a fake number" contract below. Each
// formatter therefore also rejects values past a generous
// physical ceiling (far beyond any recorded extreme), in the
// stored metric unit, before conversion.
QString formatWind(double kmh, WindUnit unit) {
    if (!std::isfinite(kmh) || kmh < 0 || kmh > 2000.0)
        return QStringLiteral("—");
    const double v = convertWind(kmh, unit);
    const QString num = unit == WindUnit::Ms
        ? QString::number(v, 'f', 1)
        : formatRounded(v);
    return num + QLatin1Char(' ') + windUnitLabel(unit);
}
QString formatPressure(double hpa, PressureUnit unit) {
    if (!std::isfinite(hpa) || hpa < 100.0 || hpa > 2000.0)
        return QStringLiteral("—");
    const double v = convertPressure(hpa, unit);
    const QString num = unit == PressureUnit::InHg
        ? QString::number(v, 'f', 2)
        : formatRounded(v);
    return num + QLatin1Char(' ') + pressureUnitLabel(unit);
}

QString formatPrecip(double mm, PrecipUnit unit) {
    if (!std::isfinite(mm) || mm < 0 || mm > 10000.0)
        return QStringLiteral("—");
    const double v = convertPrecip(mm, unit);
    const QString num = unit == PrecipUnit::Inch
        ? QString::number(v, 'f', 2)
        : QString::number(v, 'f', 1);
    return num + QLatin1Char(' ') + precipUnitLabel(unit);
}
QString formatSnow(double cm, PrecipUnit unit) {
    if (!std::isfinite(cm) || cm < 0 || cm > 10000.0)
        return QStringLiteral("—");
    if (unit == PrecipUnit::Inch)
        return QString::number(cm / 2.54, 'f', 1)
            + QStringLiteral(" in");
    return formatRounded(cm) + QStringLiteral(" cm");
}
QString formatVisibility(double km, DistanceUnit unit) {
    if (!std::isfinite(km) || km < 0 || km > 1000.0)
        return QStringLiteral("—");
    return QString::number(convertDistance(km, unit), 'f', 1)
        + QLatin1Char(' ') + distanceUnitLabel(unit);
}
QString formatElevation(double metres, DistanceUnit unit) {
    if (!std::isfinite(metres) || metres < -20000.0
        || metres > 20000.0)
        return QStringLiteral("—");
    return formatRounded(convertElevation(metres, unit))
        + QLatin1Char(' ') + elevationUnitLabel(unit);
}

} // namespace weatherunits
