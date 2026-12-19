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

QString formatWind(double kmh, WindUnit unit) {
    if (!std::isfinite(kmh) || kmh < 0) return QStringLiteral("—");
    const double v = convertWind(kmh, unit);
    const QString num = unit == WindUnit::Ms
        ? QString::number(v, 'f', 1)
        : QString::number(qRound(v));
    return num + QLatin1Char(' ') + windUnitLabel(unit);
}
QString formatPressure(double hpa, PressureUnit unit) {
    if (!std::isfinite(hpa) || hpa <= 0) return QStringLiteral("—");
    const double v = convertPressure(hpa, unit);
    const QString num = unit == PressureUnit::InHg
        ? QString::number(v, 'f', 2)
        : QString::number(qRound(v));
    return num + QLatin1Char(' ') + pressureUnitLabel(unit);
}

} // namespace weatherunits
