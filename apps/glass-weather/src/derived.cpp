#include "derived.h"
#include <QDate>
#include <QHash>
#include <QStringList>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace weatherderived {
namespace {

bool finite(double v) { return std::isfinite(v); }
bool validHumidity(double rh) { return finite(rh) && rh > 0.0 && rh <= 100.0; }
// batch428: API/stored temperatures are unbounded finite doubles,
// so a comfort formula can overflow to inf/NaN (heat index at
// 1e308 C, Magnus poles at -237.7/-243.5 C, absolute humidity at
// -273.15 C) or extrapolate below absolute zero into a negative
// absolute humidity. The optional contract is "omit a metric the
// formula cannot support" -- a non-finite or sub-absolute-zero
// result must never reach the backend's setOpt/store.
bool physicalTemp(double tempC) {
    return finite(tempC) && tempC > -273.15;
}
std::optional<double> finiteResult(double v) {
    if (!finite(v)) return std::nullopt;
    return v;
}

bool hasNum(const QVariantMap& m, const char* key) {
    QVariant v = m.value(QString::fromLatin1(key));
    if (!v.isValid() || v.isNull()) return false;
    bool ok = false;
    double d = v.toDouble(&ok);
    return ok && std::isfinite(d);
}
double num(const QVariantMap& m, const char* key) {
    return m.value(QString::fromLatin1(key)).toDouble();
}

int severityRank(const QString& severity) {
    if (severity == QStringLiteral("extreme")) return 4;
    if (severity == QStringLiteral("severe")) return 3;
    if (severity == QStringLiteral("warning")) return 2;
    if (severity == QStringLiteral("watch")) return 1;
    return 0;
}
QString severityName(int rank) {
    switch (rank) {
    case 4: return QStringLiteral("extreme");
    case 3: return QStringLiteral("severe");
    case 2: return QStringLiteral("warning");
    case 1: return QStringLiteral("watch");
    default: return QStringLiteral("advisory");
    }
}

} // namespace

std::optional<double> heatIndexC(double tempC, double humidityPct) {
    if (!physicalTemp(tempC) || !validHumidity(humidityPct))
        return std::nullopt;
    const double t = tempC * 9.0 / 5.0 + 32.0; // °F, formula's unit
    if (t < 80.0) return std::nullopt;          // outside Rothfusz domain
    const double r = humidityPct;
    double hi = -42.379 + 2.04901523 * t + 10.14333127 * r
        - 0.22475541 * t * r - 0.00683783 * t * t
        - 0.05481717 * r * r + 0.00122874 * t * t * r
        + 0.00085282 * t * r * r - 0.00000199 * t * t * r * r;
    // NWS adjustments at the humidity extremes.
    if (r < 13.0 && t >= 80.0 && t <= 112.0)
        hi -= ((13.0 - r) / 4.0)
            * std::sqrt((17.0 - std::abs(t - 95.0)) / 17.0);
    else if (r > 85.0 && t >= 80.0 && t <= 87.0)
        hi += ((r - 85.0) / 10.0) * ((87.0 - t) / 5.0);
    return finiteResult((hi - 32.0) * 5.0 / 9.0);
}

std::optional<double> windChillC(double tempC, double windKmh) {
    if (!physicalTemp(tempC) || !finite(windKmh)) return std::nullopt;
    if (tempC > 10.0 || windKmh <= 4.8) return std::nullopt;
    const double v = std::pow(windKmh, 0.16);
    return finiteResult(13.12 + 0.6215 * tempC - 11.37 * v
                        + 0.3965 * tempC * v);
}

std::optional<double> dewPointC(double tempC, double humidityPct) {
    if (!physicalTemp(tempC) || !validHumidity(humidityPct))
        return std::nullopt;
    constexpr double a = 17.27, b = 237.7;
    if (b + tempC == 0.0) return std::nullopt; // Magnus pole
    const double alpha = (a * tempC) / (b + tempC)
        + std::log(humidityPct / 100.0);
    return finiteResult((b * alpha) / (a - alpha));
}

std::optional<double> wetBulbC(double tempC, double humidityPct) {
    if (!finite(tempC) || !finite(humidityPct)) return std::nullopt;
    if (tempC < -20.0 || tempC > 50.0 || humidityPct < 5.0
        || humidityPct > 99.0)
        return std::nullopt; // Stull (2011) published validity
    const double rh = humidityPct;
    return tempC * std::atan(0.151977 * std::sqrt(rh + 8.313659))
        + std::atan(tempC + rh) - std::atan(rh - 1.676331)
        + 0.00391838 * std::pow(rh, 1.5) * std::atan(0.023101 * rh)
        - 4.686035;
}

std::optional<double> absoluteHumidityGm3(double tempC,
                                          double humidityPct) {
    if (!physicalTemp(tempC) || !validHumidity(humidityPct))
        return std::nullopt;
    // Saturation vapour pressure (hPa, Magnus over water), then the
    // ideal-gas conversion to g/m³.
    if (tempC + 243.5 == 0.0) return std::nullopt; // Magnus pole
    const double es = 6.112 * std::exp((17.67 * tempC) / (tempC + 243.5));
    return finiteResult(216.7 * (humidityPct / 100.0 * es)
                        / (tempC + 273.15));
}

QString feelsLikeDriver(double tempC, double humidityPct,
                        double windKmh) {
    if (auto hi = heatIndexC(tempC, humidityPct);
        hi && *hi - tempC >= 1.0)
        return QStringLiteral("heat index");
    if (auto wc = windChillC(tempC, windKmh);
        wc && tempC - *wc >= 1.0)
        return QStringLiteral("wind chill");
    return QString();
}

QString dewPointComfort(double dewPointC) {
    if (!finite(dewPointC)) return QString();
    if (dewPointC < 10.0) return QStringLiteral("Dry");
    if (dewPointC < 13.0) return QStringLiteral("Comfortable");
    if (dewPointC < 16.0) return QStringLiteral("Slightly humid");
    if (dewPointC < 18.0) return QStringLiteral("Humid");
    if (dewPointC < 21.0) return QStringLiteral("Very humid");
    if (dewPointC < 24.0) return QStringLiteral("Oppressive");
    return QStringLiteral("Miserable");
}

QString uvCategory(double uv) {
    if (!finite(uv) || uv < 0.0) return QString();
    if (uv < 3.0) return QStringLiteral("Low");
    if (uv < 6.0) return QStringLiteral("Moderate");
    if (uv < 8.0) return QStringLiteral("High");
    if (uv < 11.0) return QStringLiteral("Very high");
    return QStringLiteral("Extreme");
}

QString uvAdvice(double uv) {
    if (!finite(uv) || uv < 0.0) return QString();
    if (uv < 3.0) return QStringLiteral("No protection needed");
    if (uv < 6.0)
        return QStringLiteral("Seek shade at midday; sunscreen if out long");
    if (uv < 8.0)
        return QStringLiteral("Shade, hat and sunscreen advised");
    if (uv < 11.0)
        return QStringLiteral("Avoid midday sun; cover up and use sunscreen");
    return QStringLiteral("Stay out of midday sun; full protection essential");
}

QString aqiCategory(double aqi) {
    if (!finite(aqi) || aqi < 0.0) return QString();
    if (aqi <= 50.0) return QStringLiteral("Good");
    if (aqi <= 100.0) return QStringLiteral("Moderate");
    if (aqi <= 150.0)
        return QStringLiteral("Unhealthy for sensitive groups");
    if (aqi <= 200.0) return QStringLiteral("Unhealthy");
    if (aqi <= 300.0) return QStringLiteral("Very unhealthy");
    return QStringLiteral("Hazardous");
}

int beaufort(double windKmh) {
    if (!finite(windKmh) || windKmh < 0.0) return -1;
    // WMO km/h upper bounds for forces 0..11; 12 is above the last.
    static const double bounds[] = {1, 6, 12, 20, 29, 39,
                                    50, 62, 75, 89, 103, 118};
    for (int i = 0; i < 12; ++i)
        if (windKmh < bounds[i]) return i;
    return 12;
}

QString beaufortLabel(double windKmh) {
    static const char* labels[] = {
        "Calm", "Light air", "Light breeze", "Gentle breeze",
        "Moderate breeze", "Fresh breeze", "Strong breeze",
        "Near gale", "Gale", "Strong gale", "Storm",
        "Violent storm", "Hurricane force"};
    const int force = beaufort(windKmh);
    return force < 0 ? QString() : QString::fromLatin1(labels[force]);
}

QString compass16(double degrees) {
    if (!finite(degrees)) return QString();
    static const char* pts[] = {"N", "NNE", "NE", "ENE", "E", "ESE",
                                "SE", "SSE", "S", "SSW", "SW", "WSW",
                                "W", "WNW", "NW", "NNW"};
    double d = std::fmod(degrees, 360.0);
    if (d < 0.0) d += 360.0;
    return QString::fromLatin1(pts[int((d + 11.25) / 22.5) % 16]);
}

QString visibilityCategory(double km) {
    if (!finite(km) || km < 0.0) return QString();
    if (km < 0.05) return QStringLiteral("Dense fog");
    if (km < 0.2) return QStringLiteral("Thick fog");
    if (km < 1.0) return QStringLiteral("Fog");
    if (km < 4.0) return QStringLiteral("Poor visibility");
    if (km < 10.0) return QStringLiteral("Moderate visibility");
    if (km < 20.0) return QStringLiteral("Good visibility");
    if (km < 50.0) return QStringLiteral("Very clear");
    return QStringLiteral("Exceptionally clear");
}

QString cloudCoverWord(double pct) {
    if (!finite(pct) || pct < 0.0 || pct > 100.0) return QString();
    if (pct < 10.0) return QStringLiteral("Clear");
    if (pct < 30.0) return QStringLiteral("Mostly clear");
    if (pct < 60.0) return QStringLiteral("Partly cloudy");
    if (pct < 90.0) return QStringLiteral("Mostly cloudy");
    return QStringLiteral("Overcast");
}

std::optional<int> parseClockMinutes(const QString& hhmm) {
    if (hhmm.size() != 5 || hhmm.at(2) != QLatin1Char(':'))
        return std::nullopt;
    bool hOk = false, mOk = false;
    const int h = hhmm.left(2).toInt(&hOk);
    const int m = hhmm.right(2).toInt(&mOk);
    if (!hOk || !mOk || h < 0 || h > 23 || m < 0 || m > 59)
        return std::nullopt;
    return h * 60 + m;
}

namespace {
// Sunset end minute on the sunrise day's timeline. At high
// latitudes in summer the sun sets after local midnight
// (Reykjavik solstice: sunrise 02:55, sunset 00:04 the next
// calendar day) and the backend keeps only HH:mm, so a sunset
// clock earlier than an early-morning sunrise is that next-day
// sunset (+24 h), not an inverted pair (batch848). The noon
// bounds keep genuinely inverted/corrupt pairs (18:12/06:58)
// and the equal polar pair honestly absent.
std::optional<int> sunsetEndMinutes(int rise, int set) {
    if (set > rise) return set;
    if (set < rise && rise < 12 * 60 && set < 12 * 60)
        return set + 24 * 60;
    return std::nullopt;
}
} // namespace

std::optional<int> daylightMinutes(const QString& sunrise,
                                   const QString& sunset) {
    auto rise = parseClockMinutes(sunrise);
    auto set = parseClockMinutes(sunset);
    if (!rise || !set) return std::nullopt;
    auto end = sunsetEndMinutes(*rise, *set);
    if (!end) return std::nullopt;
    return *end - *rise;
}

QString solarNoon(const QString& sunrise, const QString& sunset) {
    auto rise = parseClockMinutes(sunrise);
    auto set = parseClockMinutes(sunset);
    if (!rise || !set) return QString();
    auto end = sunsetEndMinutes(*rise, *set);
    if (!end) return QString();
    const int mid = ((*rise + *end) / 2) % (24 * 60);
    return QStringLiteral("%1:%2")
        .arg(mid / 60, 2, 10, QLatin1Char('0'))
        .arg(mid % 60, 2, 10, QLatin1Char('0'));
}

std::optional<double> sunProgress(int nowMinutes,
                                  const QString& sunrise,
                                  const QString& sunset) {
    auto rise = parseClockMinutes(sunrise);
    auto set = parseClockMinutes(sunset);
    if (!rise || !set) return std::nullopt;
    auto end = sunsetEndMinutes(*rise, *set);
    if (!end) return std::nullopt;
    // Past midnight but before an after-midnight sunset is the
    // tail of yesterday's daylight, near the sunset end.
    int now = nowMinutes;
    if (*end > 24 * 60 && now < *set) now += 24 * 60;
    const double f = double(now - *rise) / double(*end - *rise);
    return std::clamp(f, 0.0, 1.0);
}

QString formatDurationMinutes(int minutes) {
    if (minutes < 0) return QString();
    const int h = minutes / 60, m = minutes % 60;
    if (h == 0) return QStringLiteral("%1 min").arg(m);
    if (m == 0) return QStringLiteral("%1 h").arg(h);
    return QStringLiteral("%1 h %2 min").arg(h).arg(m);
}

QString formatTempDelta(double deltaC, bool fahrenheit) {
    if (!finite(deltaC)) return QStringLiteral("—");
    const double v = fahrenheit ? deltaC * 9.0 / 5.0 : deltaC;
    const int rounded = qRound(v);
    return (rounded > 0 ? QStringLiteral("+") : QString())
        + QString::number(rounded)
        + (fahrenheit ? QStringLiteral("°F") : QStringLiteral("°C"));
}

QString pressureTrendWord(double deltaHpa3h) {
    if (!finite(deltaHpa3h)) return QString();
    if (deltaHpa3h <= -2.0) return QStringLiteral("Falling rapidly");
    if (deltaHpa3h < -0.5) return QStringLiteral("Falling");
    if (deltaHpa3h < 0.5) return QStringLiteral("Steady");
    if (deltaHpa3h < 2.0) return QStringLiteral("Rising");
    return QStringLiteral("Rising rapidly");
}

std::optional<double> seriesDelta(const QVariantList& series,
                                  int index, int hoursBack) {
    const int from = index - hoursBack;
    if (hoursBack <= 0 || from < 0 || index >= series.size())
        return std::nullopt;
    bool okNow = false, okThen = false;
    const double now = series.at(index).toDouble(&okNow);
    const double then = series.at(from).toDouble(&okThen);
    if (!okNow || !okThen || !finite(now) || !finite(then))
        return std::nullopt;
    return now - then;
}

PrecipOutlook precipOutlook(const QVariantList& hourly) {
    PrecipOutlook out;
    double total = 0.0;
    bool anyAmount = false;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        const QString label =
            h.value(QStringLiteral("label")).toString().trimmed();
        if (hasNum(h, "precipProb")) {
            const int prob = qRound(num(h, "precipProb"));
            if (prob > out.peakProb) {
                out.peakProb = prob;
                out.peakLabel = label;
            }
            if (prob >= 50 && out.firstLikelyLabel.isEmpty())
                out.firstLikelyLabel = label;
        }
        if (hasNum(h, "precip") && num(h, "precip") >= 0.0) {
            anyAmount = true;
            total += num(h, "precip");
            if (num(h, "precip") > 0.0) ++out.wetHours;
        }
    }
    if (anyAmount) out.totalMm = total;
    return out;
}

double precipProbFraction(double probPct) {
    if (!finite(probPct)) return 0.0;
    return std::clamp(probPct / 100.0, 0.0, 1.0);
}

AlertSummary alertSummary(const QVariantList& alerts) {
    AlertSummary out;
    int highestRank = -1;
    for (const QVariant& v : alerts) {
        QVariantMap a = v.toMap();
        if (a.value(QStringLiteral("title")).toString().trimmed().isEmpty())
            continue; // not a real alert row
        ++out.total;
        if (a.value(QStringLiteral("official")).toBool()) ++out.official;
        const int rank = severityRank(
            a.value(QStringLiteral("severity")).toString());
        highestRank = std::max(highestRank, rank);
        switch (rank) {
        case 4: ++out.extreme; break;
        case 3: ++out.severe; break;
        case 2: ++out.warning; break;
        case 1: ++out.watch; break;
        default: ++out.advisory; break;
        }
    }
    if (out.total > 0) out.highest = severityName(highestRank);
    return out;
}

QString alertSummaryText(const QVariantList& alerts) {
    const AlertSummary s = alertSummary(alerts);
    if (s.total == 0) return QString();
    QString highest = s.highest;
    if (!highest.isEmpty()) highest[0] = highest.at(0).toUpper();
    QString text = QStringLiteral("%1 alert%2 · highest %3")
                       .arg(s.total)
                       .arg(s.total == 1 ? QString() : QStringLiteral("s"),
                            highest);
    if (s.official > 0)
        text += QStringLiteral(" · %1 official").arg(s.official);
    return text;
}

WeekInsights weekInsights(const QVariantList& daily) {
    WeekInsights out;
    double sumHi = 0.0, sumLo = 0.0, totalPrecip = 0.0;
    double totalSnow = 0.0, sumDiurnal = 0.0;
    int nHi = 0, nLo = 0, nDiurnal = 0;
    bool anyPrecip = false, anySnow = false;
    double bestHi = 0.0, bestLo = 0.0, bestPrecip = -1.0;
    double bestGust = -1.0, bestSunshine = -1.0;
    for (const QVariant& v : daily) {
        QVariantMap d = v.toMap();
        const QString day =
            d.value(QStringLiteral("day")).toString().trimmed();
        if (hasNum(d, "hi")) {
            sumHi += num(d, "hi");
            ++nHi;
            if (out.warmestDay.isEmpty() || num(d, "hi") > bestHi) {
                bestHi = num(d, "hi");
                out.warmestDay = day;
            }
        }
        if (hasNum(d, "lo")) {
            sumLo += num(d, "lo");
            ++nLo;
            if (out.coldestDay.isEmpty() || num(d, "lo") < bestLo) {
                bestLo = num(d, "lo");
                out.coldestDay = day;
            }
        }
        if (hasNum(d, "hi") && hasNum(d, "lo")
            && num(d, "hi") >= num(d, "lo")) {
            sumDiurnal += num(d, "hi") - num(d, "lo");
            ++nDiurnal;
        }
        // Windiest by gust max when reported, else sustained max.
        const double gust = hasNum(d, "gustMax") ? num(d, "gustMax")
                            : hasNum(d, "windMax") ? num(d, "windMax")
                                                   : -1.0;
        if (gust > bestGust) { bestGust = gust; out.windiestDay = day; }
        if (hasNum(d, "sunshineHours")
            && num(d, "sunshineHours") > bestSunshine) {
            bestSunshine = num(d, "sunshineHours");
            out.sunniestDay = day;
        }
        if (hasNum(d, "snowSum") && num(d, "snowSum") >= 0.0) {
            anySnow = true;
            totalSnow += num(d, "snowSum");
        }
        if (hasNum(d, "precipSum") && num(d, "precipSum") >= 0.0) {
            anyPrecip = true;
            totalPrecip += num(d, "precipSum");
            if (num(d, "precipSum") > bestPrecip) {
                bestPrecip = num(d, "precipSum");
                out.wettestDay = day;
            }
        }
    }
    if (nHi > 0) out.avgHiC = sumHi / nHi;
    if (nLo > 0) out.avgLoC = sumLo / nLo;
    if (anyPrecip) out.totalPrecipMm = totalPrecip;
    if (anySnow) out.totalSnowCm = totalSnow;
    if (nDiurnal > 0) out.avgDiurnalC = sumDiurnal / nDiurnal;
    if (bestGust < 0.0) out.windiestDay.clear();
    if (bestSunshine < 0.0) out.sunniestDay.clear();
    return out;
}


UvOutlook uvOutlook(const QVariantList& hourly) {
    UvOutlook out;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!hasNum(h, "uv") || num(h, "uv") < 0.0) continue;
        const double uv = num(h, "uv");
        const QString label =
            h.value(QStringLiteral("label")).toString().trimmed();
        if (!out.peak || uv > *out.peak) {
            out.peak = uv;
            out.peakLabel = label;
        }
        if (uv >= 3.0) {
            ++out.hoursAtLeast3;
            if (out.protectFrom.isEmpty()) out.protectFrom = label;
            out.protectUntil = label;
        }
        if (uv >= 6.0) ++out.hoursAtLeast6;
    }
    return out;
}

TempOutlook tempOutlook(const QVariantList& hourly) {
    TempOutlook out;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        const QString label =
            h.value(QStringLiteral("label")).toString().trimmed();
        if (hasNum(h, "temp")) {
            const double t = num(h, "temp");
            if (!out.minTempC || t < *out.minTempC) {
                out.minTempC = t;
                out.minLabel = label;
            }
            if (!out.maxTempC || t > *out.maxTempC) {
                out.maxTempC = t;
                out.maxLabel = label;
            }
        }
        if (hasNum(h, "feels")) {
            const double f = num(h, "feels");
            if (!out.minFeelsC || f < *out.minFeelsC) out.minFeelsC = f;
            if (!out.maxFeelsC || f > *out.maxFeelsC) out.maxFeelsC = f;
        }
    }
    return out;
}

WindOutlook windOutlook(const QVariantList& hourly) {
    WindOutlook out;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (hasNum(h, "wind") && num(h, "wind") >= 0.0
            && (!out.peakWindKmh || num(h, "wind") > *out.peakWindKmh))
            out.peakWindKmh = num(h, "wind");
        if (hasNum(h, "gust") && num(h, "gust") >= 0.0
            && (!out.peakGustKmh || num(h, "gust") > *out.peakGustKmh)) {
            out.peakGustKmh = num(h, "gust");
            out.peakGustLabel =
                h.value(QStringLiteral("label")).toString().trimmed();
            out.peakGustCompass = hasNum(h, "windDir")
                ? compass16(num(h, "windDir")) : QString();
        }
    }
    return out;
}

FogOutlook fogOutlook(const QVariantList& hourly) {
    FogOutlook out;
    double spreadHumidity = -1.0;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (hasNum(h, "visibilityKm") && num(h, "visibilityKm") >= 0.0
            && (!out.minVisibilityKm
                || num(h, "visibilityKm") < *out.minVisibilityKm)) {
            out.minVisibilityKm = num(h, "visibilityKm");
            out.minVisibilityLabel =
                h.value(QStringLiteral("label")).toString().trimmed();
        }
        if (hasNum(h, "temp") && hasNum(h, "dewPoint")) {
            const double spread = num(h, "temp") - num(h, "dewPoint");
            if (!out.minSpreadC || spread < *out.minSpreadC) {
                out.minSpreadC = spread;
                spreadHumidity = hasNum(h, "humidity")
                    ? num(h, "humidity") : -1.0;
            }
        }
    }
    if (!out.minVisibilityKm && !out.minSpreadC) return out;
    const bool visHigh = out.minVisibilityKm && *out.minVisibilityKm < 1.0;
    const bool visModerate =
        out.minVisibilityKm && *out.minVisibilityKm < 4.0;
    const bool spreadHigh = out.minSpreadC && *out.minSpreadC <= 1.0
        && spreadHumidity >= 95.0;
    const bool spreadModerate = out.minSpreadC
        && *out.minSpreadC <= 2.5 && spreadHumidity >= 90.0;
    out.word = (visHigh || spreadHigh)
        ? QStringLiteral("High fog risk")
        : (visModerate || spreadModerate)
              ? QStringLiteral("Moderate fog risk")
              : QStringLiteral("Low fog risk");
    return out;
}

FrostOutlook frostOutlook(const QVariantList& hourly) {
    FrostOutlook out;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!hasNum(h, "temp")) continue;
        if (!out.minTempC || num(h, "temp") < *out.minTempC) {
            out.minTempC = num(h, "temp");
            out.minLabel =
                h.value(QStringLiteral("label")).toString().trimmed();
        }
    }
    if (out.minTempC) {
        if (*out.minTempC <= 0.0)
            out.word = QStringLiteral("Frost likely");
        else if (*out.minTempC <= 2.0)
            out.word = QStringLiteral("Frost possible");
    }
    return out;
}

RainStart rainStart(const QVariantList& hourly) {
    RainStart out;
    for (int i = 0; i < hourly.size(); ++i) {
        QVariantMap h = hourly.at(i).toMap();
        const bool likely =
            (hasNum(h, "precipProb") && num(h, "precipProb") >= 50.0)
            || (hasNum(h, "precip") && num(h, "precip") >= 0.1);
        if (likely) {
            out.inHours = i;
            out.label =
                h.value(QStringLiteral("label")).toString().trimmed();
            return out;
        }
    }
    return out;
}

QString pollenCategory(double grainsPerM3) {
    if (!finite(grainsPerM3) || grainsPerM3 < 0.0) return QString();
    if (grainsPerM3 < 1.0) return QStringLiteral("None");
    if (grainsPerM3 < 10.0) return QStringLiteral("Low");
    if (grainsPerM3 < 50.0) return QStringLiteral("Moderate");
    if (grainsPerM3 < 200.0) return QStringLiteral("High");
    return QStringLiteral("Very high");
}

PollenReading dominantPollen(const QVariantMap& byType) {
    PollenReading out;
    // CAMS types as the backend keys them (display name -> value).
    for (auto it = byType.begin(); it != byType.end(); ++it) {
        bool ok = false;
        const double v = it.value().toDouble(&ok);
        if (!ok || !finite(v) || v < 0.0) continue;
        if (!out.value || v > *out.value) {
            out.value = v;
            out.type = it.key();
        }
    }
    if (out.value) out.category = pollenCategory(*out.value);
    return out;
}

QVariantList placeComparison(const QVariantList& places,
                             int selectedIndex) {
    QVariantList rows;
    std::optional<double> selectedTemp, selFeels, selHum, selWind, selAqi, selProb;
    if (selectedIndex >= 0 && selectedIndex < places.size()) {
        QVariantMap sel = places.at(selectedIndex).toMap();
        if (sel.value(QStringLiteral("hasData")).toBool()) {
            if (hasNum(sel, "temp")) selectedTemp = num(sel, "temp");
            if (hasNum(sel,"feels")) selFeels=num(sel,"feels");
            if (hasNum(sel,"humidity")) selHum=num(sel,"humidity");
            if (hasNum(sel,"wind")) selWind=num(sel,"wind");
            if (hasNum(sel,"aqi")) selAqi=num(sel,"aqi");
            if (hasNum(sel,"precipPeakProb")) selProb=num(sel,"precipPeakProb");
        }
    }
    for (int i = 0; i < places.size(); ++i) {
        QVariantMap p = places.at(i).toMap();
        QVariantMap row;
        QString name = p.value(QStringLiteral("nickname"))
                           .toString().trimmed();
        if (name.isEmpty())
            name = p.value(QStringLiteral("name")).toString().trimmed();
        row[QStringLiteral("name")] = name;
        row[QStringLiteral("index")] = i;
        row[QStringLiteral("selected")] = i == selectedIndex;
        const bool hasData =
            p.value(QStringLiteral("hasData")).toBool();
        row[QStringLiteral("hasData")] = hasData;
        if (hasData) {
            if (hasNum(p, "temp")) {
                row[QStringLiteral("tempC")] = num(p, "temp");
                if (selectedTemp)
                    row[QStringLiteral("deltaC")] =
                        num(p, "temp") - *selectedTemp;
            }
            QString condition =
                p.value(QStringLiteral("condition")).toString().trimmed();
            if (!condition.isEmpty())
                row[QStringLiteral("condition")] = condition;
            if (hasNum(p, "hi")) row[QStringLiteral("hiC")] = num(p, "hi");
            if (hasNum(p, "lo")) row[QStringLiteral("loC")] = num(p, "lo");
            if (hasNum(p, "wind") && num(p, "wind") >= 0.0)
                row[QStringLiteral("windKmh")] = num(p, "wind");
            if (hasNum(p, "aqi")) row[QStringLiteral("aqi")] = num(p, "aqi");
            if (hasNum(p, "precipPeakProb")
                && num(p, "precipPeakProb") >= 0.0)
                row[QStringLiteral("precipPeakProb")] =
                    num(p, "precipPeakProb");
            if (hasNum(p, "feels"))
                row[QStringLiteral("feelsC")] = num(p, "feels");
            if (hasNum(p, "humidity"))
                row[QStringLiteral("humidity")] = num(p, "humidity");
            if (hasNum(p, "uvMax") && num(p, "uvMax") >= 0.0)
                row[QStringLiteral("uvMax")] = num(p, "uvMax");
            if (!row.value(QStringLiteral("selected")).toBool()) {
                if (selFeels && hasNum(p,"feels"))
                    row[QStringLiteral("feelsDeltaC")]=num(p,"feels")-*selFeels;
                if (selHum && hasNum(p,"humidity"))
                    row[QStringLiteral("humidityDelta")]=num(p,"humidity")-*selHum;
                if (selWind && hasNum(p,"wind"))
                    row[QStringLiteral("windDeltaKmh")]=num(p,"wind")-*selWind;
                if (selAqi && hasNum(p,"aqi"))
                    row[QStringLiteral("aqiDelta")]=num(p,"aqi")-*selAqi;
                if (selProb && hasNum(p,"precipPeakProb") && num(p,"precipPeakProb")>=0)
                    row[QStringLiteral("precipProbDelta")]=num(p,"precipPeakProb")-*selProb;
            }
        }
        rows << row;
    }
    return rows;
}


// --- Comfort / air (second batch) ------------------------------------

std::optional<double> humidexC(double tempC, double humidityPct) {
    if (!physicalTemp(tempC) || tempC < 20.0) return std::nullopt;
    auto dew = dewPointC(tempC, humidityPct);
    if (!dew) return std::nullopt;
    const double e = 6.11 * std::exp(5417.7530
        * (1.0 / 273.16 - 1.0 / (*dew + 273.15))); // vapour press. hPa
    return finiteResult(tempC + 0.5555 * (e - 10.0)); // batch1113
}

QString humidexCategory(double humidex) {
    if (!finite(humidex)) return QString();
    if (humidex < 30.0) return QStringLiteral("Comfortable");
    if (humidex < 40.0) return QStringLiteral("Some discomfort");
    if (humidex <= 45.0) return QStringLiteral("Great discomfort");
    return QStringLiteral("Dangerous");
}

std::optional<double> vapourPressureDeficitKpa(double tempC,
                                               double humidityPct) {
    // batch1113: batch428's optional contract applies here too --
    // at/below the Magnus pole (-237.3) or absolute zero the
    // formula returns inf / an astronomic deficit, not a metric.
    if (!physicalTemp(tempC) || tempC <= -237.3
        || !validHumidity(humidityPct))
        return std::nullopt;
    const double es = 0.6108
        * std::exp(17.27 * tempC / (tempC + 237.3)); // kPa (FAO-56)
    return finiteResult(es * (1.0 - humidityPct / 100.0));
}

QString vpdWord(double kpa) {
    if (!finite(kpa) || kpa < 0.0) return QString();
    if (kpa < 0.45) return QStringLiteral("Low drying demand");
    if (kpa < 1.25) return QStringLiteral("Moderate drying demand");
    if (kpa < 2.0) return QStringLiteral("High drying demand");
    return QStringLiteral("Very high drying demand");
}

std::optional<double> frostPointC(double dewPointC) {
    // batch1113: below the Magnus pole (-243.5) this returned
    // -265.5, and below absolute zero -346 -- omit instead.
    if (!physicalTemp(dewPointC) || dewPointC <= -243.5
        || dewPointC >= 0.0)
        return std::nullopt;
    // Vapour pressure from the dew point (Magnus over water), then
    // inverted over ice (a=21.875, b=265.5): frost forms a little
    // above the dew point.
    const double e = 6.112 * std::exp(17.67 * dewPointC
                                      / (dewPointC + 243.5));
    const double alpha = std::log(e / 6.112);
    return finiteResult(265.5 * alpha / (21.875 - alpha));
}

std::optional<double> gustFactor(double windKmh, double gustKmh) {
    if (!finite(windKmh) || !finite(gustKmh) || windKmh < 5.0
        || gustKmh < 0.0)
        return std::nullopt;
    return gustKmh / windKmh;
}

QString gustinessWord(double factor) {
    if (!finite(factor) || factor < 0.0) return QString();
    if (factor < 1.3) return QStringLiteral("Steady wind");
    if (factor < 1.6) return QStringLiteral("Gusty");
    if (factor < 2.0) return QStringLiteral("Very gusty");
    return QStringLiteral("Extremely gusty");
}

std::optional<double> densityAltitudeM(double surfacePressureHpa,
                                       double tempC) {
    if (!finite(surfacePressureHpa) || !physicalTemp(tempC)
        || surfacePressureHpa < 300.0 || surfacePressureHpa > 1100.0)
        return std::nullopt;
    const double pressureAlt = 44330.0
        * (1.0 - std::pow(surfacePressureHpa / 1013.25, 0.1903));
    const double isaTemp = 15.0 - 0.0065 * pressureAlt;
    return finiteResult(pressureAlt + 36.6 * (tempC - isaTemp)); // batch1113
}

std::optional<double> diurnalRangeC(double hiC, double loC) {
    if (!physicalTemp(hiC) || !physicalTemp(loC) || hiC < loC)
        return std::nullopt;
    return finiteResult(hiC - loC); // batch1113: overflow -> omit
}

QString diurnalRangeWord(double rangeC) {
    if (!finite(rangeC) || rangeC < 0.0) return QString();
    if (rangeC < 5.0) return QStringLiteral("Small day–night swing");
    if (rangeC < 10.0) return QStringLiteral("Moderate day–night swing");
    if (rangeC < 15.0) return QStringLiteral("Large day–night swing");
    return QStringLiteral("Very large day–night swing");
}

std::optional<double> sunshineFraction(double sunshineSecs,
                                       double daylightSecs) {
    if (!finite(sunshineSecs) || !finite(daylightSecs)
        || daylightSecs <= 0.0 || sunshineSecs < 0.0)
        return std::nullopt;
    return std::clamp(sunshineSecs / daylightSecs, 0.0, 1.0);
}

QString europeanAqiCategory(double aqi) {
    if (!finite(aqi) || aqi < 0.0) return QString();
    if (aqi <= 20.0) return QStringLiteral("Good");
    if (aqi <= 40.0) return QStringLiteral("Fair");
    if (aqi <= 60.0) return QStringLiteral("Moderate");
    if (aqi <= 80.0) return QStringLiteral("Poor");
    if (aqi <= 100.0) return QStringLiteral("Very poor");
    return QStringLiteral("Extremely poor");
}

QString capeCategory(double capeJkg) {
    if (!finite(capeJkg) || capeJkg < 0.0) return QString();
    if (capeJkg < 300.0) return QStringLiteral("Little instability");
    if (capeJkg < 1000.0) return QStringLiteral("Weak instability");
    if (capeJkg < 2500.0) return QStringLiteral("Moderate instability");
    if (capeJkg < 4000.0) return QStringLiteral("Strong instability");
    return QStringLiteral("Extreme instability");
}

QString cloudLayerWord(double lowPct, double midPct, double highPct) {
    for (double v : {lowPct, midPct, highPct})
        if (!finite(v) || v < 0.0 || v > 100.0) return QString();
    const double top = std::max({lowPct, midPct, highPct});
    if (top < 10.0) return QStringLiteral("Mostly clear aloft");
    if (top == lowPct) return QStringLiteral("Low cloud dominant");
    if (top == midPct) return QStringLiteral("Mid-level cloud dominant");
    return QStringLiteral("High cloud dominant");
}

QString moonDistanceWord(double distanceKm) {
    if (!finite(distanceKm) || distanceKm <= 0.0) return QString();
    if (distanceKm < 363300.0)
        return QStringLiteral("Near perigee — closer than usual");
    if (distanceKm > 405500.0)
        return QStringLiteral("Near apogee — farther than usual");
    return QStringLiteral("Average distance");
}

QString et0Word(double mmPerDay) {
    if (!finite(mmPerDay) || mmPerDay < 0.0) return QString();
    if (mmPerDay < 2.0) return QStringLiteral("Low evaporation demand");
    if (mmPerDay < 4.0)
        return QStringLiteral("Moderate evaporation demand");
    if (mmPerDay < 6.0) return QStringLiteral("High evaporation demand");
    return QStringLiteral("Very high evaporation demand");
}

PollutantReading dominantPollutant(const QVariantMap& byNameUgM3) {
    // WHO guideline values (µg/m³); averaging periods differ per
    // pollutant, hence "ratio to guideline", not an index.
    static const QHash<QString, double> guideline{
        {QStringLiteral("PM2.5"), 15.0}, {QStringLiteral("PM10"), 45.0},
        {QStringLiteral("Nitrogen dioxide"), 25.0},
        {QStringLiteral("Sulphur dioxide"), 40.0},
        {QStringLiteral("Ozone"), 100.0},
        {QStringLiteral("Carbon monoxide"), 4000.0}};
    PollutantReading out;
    for (auto it = byNameUgM3.begin(); it != byNameUgM3.end(); ++it) {
        auto g = guideline.find(it.key());
        if (g == guideline.end()) continue;
        bool ok = false;
        const double v = it.value().toDouble(&ok);
        if (!ok || !finite(v) || v < 0.0) continue;
        const double ratio = v / *g;
        if (!out.ratioToWho || ratio > *out.ratioToWho) {
            out.name = it.key();
            out.valueUgM3 = v;
            out.ratioToWho = ratio;
        }
    }
    return out;
}

// --- Next-24 h outlooks (second batch) -------------------------------

TrendOutlook tempTrendOutlook(const QVariantList& hourly) {
    TrendOutlook out;
    if (hourly.isEmpty()) return out;
    QVariantMap first = hourly.first().toMap();
    if (!hasNum(first, "temp")) return out;
    const double base = num(first, "temp");
    auto deltaAt = [&](int i) -> std::optional<double> {
        if (i >= hourly.size()) return std::nullopt;
        QVariantMap h = hourly.at(i).toMap();
        if (!hasNum(h, "temp")) return std::nullopt;
        return num(h, "temp") - base;
    };
    out.delta3hC = deltaAt(3);
    out.delta6hC = deltaAt(6);
    const std::optional<double> d =
        out.delta6hC ? out.delta6hC : out.delta3hC;
    if (!d) return out;
    if (*d >= 4.0) out.word = QStringLiteral("Warming rapidly");
    else if (*d >= 1.5) out.word = QStringLiteral("Warming");
    else if (*d <= -4.0) out.word = QStringLiteral("Cooling rapidly");
    else if (*d <= -1.5) out.word = QStringLiteral("Cooling");
    else out.word = QStringLiteral("Steady");
    return out;
}

namespace {
RangeOutlook rangeOutlook(const QVariantList& hourly, const char* key,
                          double minValid, double maxValid) {
    RangeOutlook out;
    double sum = 0.0;
    int n = 0;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!hasNum(h, key)) continue;
        const double x = num(h, key);
        if (x < minValid || x > maxValid) continue;
        const QString label =
            h.value(QStringLiteral("label")).toString().trimmed();
        if (!out.min || x < *out.min) { out.min = x; out.minLabel = label; }
        if (!out.max || x > *out.max) { out.max = x; out.maxLabel = label; }
        sum += x;
        ++n;
    }
    if (n > 0) out.mean = sum / n;
    return out;
}
} // namespace

RangeOutlook humidityOutlook(const QVariantList& hourly) {
    return rangeOutlook(hourly, "humidity", 0.0, 100.0);
}
RangeOutlook pressureOutlook(const QVariantList& hourly) {
    return rangeOutlook(hourly, "pressure", 800.0, 1100.0);
}
RangeOutlook cloudOutlook(const QVariantList& hourly) {
    return rangeOutlook(hourly, "cloud", 0.0, 100.0);
}

PrecipTypeOutlook precipTypeOutlook(const QVariantList& hourly) {
    PrecipTypeOutlook out;
    double rain = 0.0, showers = 0.0, snow = 0.0;
    bool anyRain = false, anyShowers = false, anySnow = false;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (hasNum(h, "rain") && num(h, "rain") >= 0.0) {
            anyRain = true; rain += num(h, "rain");
        }
        if (hasNum(h, "showers") && num(h, "showers") >= 0.0) {
            anyShowers = true; showers += num(h, "showers");
        }
        if (hasNum(h, "snowfall") && num(h, "snowfall") >= 0.0) {
            anySnow = true; snow += num(h, "snowfall");
            if (num(h, "snowfall") > 0.0) ++out.snowHours;
        }
    }
    if (anyRain) out.rainMm = rain;
    if (anyShowers) out.showersMm = showers;
    if (anySnow) out.snowCm = snow;
    // Compare like with like: snow cm counts as ~1 mm water each
    // (the usual 10:1 rule) only for naming the dominant type.
    const double snowWaterMm = anySnow ? snow : 0.0;
    const double best = std::max({anyRain ? rain : 0.0,
                                  anyShowers ? showers : 0.0,
                                  snowWaterMm});
    if (best > 0.0) {
        if (best == snowWaterMm && snow > 0.0)
            out.dominant = QStringLiteral("Snow");
        else if (best == (anyShowers ? showers : 0.0) && showers > 0.0)
            out.dominant = QStringLiteral("Showers");
        else
            out.dominant = QStringLiteral("Rain");
    }
    return out;
}

CapeOutlook capeOutlook(const QVariantList& hourly) {
    CapeOutlook out;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!hasNum(h, "cape") || num(h, "cape") < 0.0) continue;
        if (!out.peakJkg || num(h, "cape") > *out.peakJkg) {
            out.peakJkg = num(h, "cape");
            out.peakLabel =
                h.value(QStringLiteral("label")).toString().trimmed();
        }
    }
    if (out.peakJkg) out.category = capeCategory(*out.peakJkg);
    return out;
}

FreezingOutlook freezingOutlook(const QVariantList& hourly,
                                double elevationM) {
    FreezingOutlook out;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!hasNum(h, "freezingLevel")) continue;
        const double x = num(h, "freezingLevel");
        if (!out.minM || x < *out.minM) out.minM = x;
        if (!out.maxM || x > *out.maxM) out.maxM = x;
    }
    if (out.minM && finite(elevationM)) {
        if (*out.minM <= elevationM)
            out.word = QStringLiteral(
                "Freezing level at/below this place — snow can "
                "reach the ground here");
        else if (*out.minM <= elevationM + 300.0)
            out.word = QStringLiteral(
                "Freezing level just above this place — wintry "
                "mix possible");
        else
            out.word = QStringLiteral(
                "Freezing level well above this place");
    }
    return out;
}

RadiationOutlook radiationOutlook(const QVariantList& hourly) {
    RadiationOutlook out;
    double total = 0.0;
    bool any = false;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!hasNum(h, "radiation") || num(h, "radiation") < 0.0)
            continue;
        any = true;
        total += num(h, "radiation"); // W/m² for an hour = Wh/m²
        if (!out.peakWm2 || num(h, "radiation") > *out.peakWm2) {
            out.peakWm2 = num(h, "radiation");
            out.peakLabel =
                h.value(QStringLiteral("label")).toString().trimmed();
        }
    }
    if (any) out.totalWhM2 = total;
    return out;
}

OutdoorWindow bestOutdoorWindow(const QVariantList& hourly) {
    OutdoorWindow out;
    auto hourScore = [](const QVariantMap& h) -> std::optional<double> {
        const double feels = hasNum(h, "feels") ? num(h, "feels")
                             : hasNum(h, "temp") ? num(h, "temp")
                                                 : 0.0;
        if (!hasNum(h, "feels") && !hasNum(h, "temp"))
            return std::nullopt;
        double score = 100.0;
        score -= std::min(45.0, std::abs(feels - 21.0) * 3.0);
        if (hasNum(h, "precipProb"))
            score -= std::clamp(num(h, "precipProb"), 0.0, 100.0) * 0.4;
        if (hasNum(h, "precip") && num(h, "precip") > 0.0)
            score -= std::min(30.0, num(h, "precip") * 20.0);
        if (hasNum(h, "wind") && num(h, "wind") > 20.0)
            score -= std::min(25.0, num(h, "wind") - 20.0);
        if (hasNum(h, "uv") && num(h, "uv") >= 6.0)
            score -= std::min(20.0, (num(h, "uv") - 5.0) * 4.0);
        if (hasNum(h, "visibilityKm") && num(h, "visibilityKm") >= 0.0
            && num(h, "visibilityKm") < 2.0)
            score -= 20.0;
        if (hasNum(h, "code") && num(h, "code") >= 95.0)
            score -= 40.0;
        return std::clamp(score, 0.0, 100.0);
    };
    double best = -1.0;
    for (int i = 0; i + 1 < hourly.size(); ++i) {
        auto a = hourScore(hourly.at(i).toMap());
        auto b = hourScore(hourly.at(i + 1).toMap());
        if (!a || !b) continue;
        const double mean = (*a + *b) / 2.0;
        if (mean > best) {
            best = mean;
            out.fromLabel = hourly.at(i).toMap()
                .value(QStringLiteral("label")).toString().trimmed();
            out.untilLabel = hourly.at(i + 1).toMap()
                .value(QStringLiteral("label")).toString().trimmed();
        }
    }
    if (best < 0.0) return OutdoorWindow{};
    out.score = qRound(best);
    out.word = best >= 85.0 ? QStringLiteral("Excellent")
               : best >= 70.0 ? QStringLiteral("Good")
               : best >= 50.0 ? QStringLiteral("Fair")
                              : QStringLiteral("Poor");
    return out;
}

QString clothingAdvice(double feelsC, double windKmh,
                       double precipProbPeak, double uvPeak) {
    if (!finite(feelsC)) return QString();
    QString base;
    if (feelsC <= -10.0)
        base = QStringLiteral("Heavy insulated layers, hat and gloves");
    else if (feelsC <= 0.0)
        base = QStringLiteral("Warm coat, hat and gloves");
    else if (feelsC <= 8.0)
        base = QStringLiteral("Coat or heavy jacket");
    else if (feelsC <= 14.0)
        base = QStringLiteral("Jacket or warm layers");
    else if (feelsC <= 20.0)
        base = QStringLiteral("Light layers");
    else if (feelsC <= 27.0)
        base = QStringLiteral("Light clothing");
    else
        base = QStringLiteral("Light, breathable clothing; carry water");
    QStringList extras;
    if (finite(precipProbPeak) && precipProbPeak >= 50.0)
        extras << QStringLiteral("waterproof layer / umbrella");
    if (finite(windKmh) && windKmh >= 40.0)
        extras << QStringLiteral("windproof outer layer");
    if (finite(uvPeak) && uvPeak >= 6.0)
        extras << QStringLiteral("hat and sunscreen");
    if (!extras.isEmpty())
        base += QStringLiteral(" + ") + extras.join(QStringLiteral(", "));
    return base;
}

// --- Activity / health / timing (third batch) ----------------------

namespace {
ActivityScore scored(double raw) {
    ActivityScore out;
    const double v = std::clamp(raw, 0.0, 100.0);
    out.score = qRound(v);
    out.word = v >= 85.0 ? QStringLiteral("Excellent")
               : v >= 70.0 ? QStringLiteral("Good")
               : v >= 50.0 ? QStringLiteral("Fair")
               : v >= 30.0 ? QStringLiteral("Poor")
                           : QStringLiteral("Avoid");
    return out;
}
bool knownProb(double prob) { return finite(prob) && prob >= 0.0; }
} // namespace

ActivityScore runningComfort(double feelsC, double humidityPct,
                             double windKmh, double precipProbPeak,
                             double uvPeak) {
    if (!finite(feelsC) || !validHumidity(humidityPct)
        || !finite(windKmh) || windKmh < 0.0)
        return ActivityScore{};
    double score = 100.0;
    score -= std::min(55.0, std::abs(feelsC - 10.0) * 2.6);
    if (humidityPct > 60.0)
        score -= std::min(20.0, (humidityPct - 60.0) * 0.5);
    if (windKmh > 25.0)
        score -= std::min(20.0, (windKmh - 25.0) * 0.8);
    if (knownProb(precipProbPeak))
        score -= std::clamp(precipProbPeak, 0.0, 100.0) * 0.35;
    if (finite(uvPeak) && uvPeak >= 6.0)
        score -= std::min(15.0, (uvPeak - 5.0) * 3.0);
    return scored(score);
}

ActivityScore cyclingComfort(double feelsC, double windKmh,
                             double gustKmh, double precipProbPeak) {
    if (!finite(feelsC) || !finite(windKmh) || windKmh < 0.0)
        return ActivityScore{};
    double score = 100.0;
    score -= std::min(50.0, std::abs(feelsC - 16.0) * 2.2);
    if (windKmh > 15.0)
        score -= std::min(35.0, (windKmh - 15.0) * 1.4);
    if (finite(gustKmh) && gustKmh > 40.0)
        score -= std::min(25.0, (gustKmh - 40.0) * 0.8);
    if (knownProb(precipProbPeak))
        score -= std::clamp(precipProbPeak, 0.0, 100.0) * 0.4;
    return scored(score);
}

ActivityScore laundryDrying(double tempC, double humidityPct,
                            double windKmh, double precipProbPeak,
                            double cloudPct) {
    if (!finite(tempC) || !validHumidity(humidityPct)
        || !finite(windKmh) || windKmh < 0.0)
        return ActivityScore{};
    // Drying demand drives it: VPD near 1.2 kPa dries fast.
    auto vpd = vapourPressureDeficitKpa(tempC, humidityPct);
    double score = vpd ? std::clamp(*vpd / 1.2, 0.0, 1.0) * 65.0 : 0.0;
    score += std::min(20.0, windKmh * 1.2); // breeze, saturating
    if (finite(cloudPct) && cloudPct >= 0.0 && cloudPct <= 100.0)
        score += (100.0 - cloudPct) * 0.15; // sun helps
    else
        score += 7.5; // unknown cloud: neutral, not assumed sunny
    if (knownProb(precipProbPeak))
        score -= std::clamp(precipProbPeak, 0.0, 100.0) * 0.6;
    return scored(score);
}

ActivityScore stargazingOutlook(const QVariantList& hourly,
                                double moonIllumPct) {
    double cloudSum = 0.0, humSum = 0.0;
    int cloudN = 0, humN = 0;
    std::optional<double> minVis;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!h.contains(QStringLiteral("isDay"))
            || h.value(QStringLiteral("isDay")).toBool())
            continue; // night hours only
        if (hasNum(h, "cloud") && num(h, "cloud") >= 0.0
            && num(h, "cloud") <= 100.0) {
            cloudSum += num(h, "cloud");
            ++cloudN;
        }
        if (hasNum(h, "humidity") && num(h, "humidity") >= 0.0
            && num(h, "humidity") <= 100.0) {
            humSum += num(h, "humidity");
            ++humN;
        }
        if (hasNum(h, "visibilityKm") && num(h, "visibilityKm") >= 0.0
            && (!minVis || num(h, "visibilityKm") < *minVis))
            minVis = num(h, "visibilityKm");
    }
    if (cloudN < 2) return ActivityScore{};
    double score = 100.0 - (cloudSum / cloudN) * 0.85;
    if (humN > 0 && humSum / humN > 80.0)
        score -= std::min(15.0, (humSum / humN - 80.0) * 0.75);
    if (minVis && *minVis < 2.0) score -= 25.0; // fog tonight
    if (finite(moonIllumPct) && moonIllumPct >= 0.0
        && moonIllumPct <= 100.0)
        score -= moonIllumPct * 0.18; // moonlight washes out faint sky
    return scored(score);
}

QString drivingRiskWord(double visibilityKm, double precipMm,
                        double gustKmh, int weatherCode) {
    const bool visKnown = finite(visibilityKm) && visibilityKm >= 0.0;
    const bool precipKnown = finite(precipMm) && precipMm >= 0.0;
    const bool gustKnown = finite(gustKmh) && gustKmh >= 0.0;
    if (!visKnown && !precipKnown && !gustKnown && weatherCode < 0)
        return QString();
    int risk = 0; // 0 good, 1 fair, 2 poor, 3 hazardous
    if (visKnown) {
        if (visibilityKm < 0.2) risk = std::max(risk, 3);
        else if (visibilityKm < 1.0) risk = std::max(risk, 2);
        else if (visibilityKm < 4.0) risk = std::max(risk, 1);
    }
    if (precipKnown) {
        if (precipMm >= 10.0) risk = std::max(risk, 3);
        else if (precipMm >= 2.5) risk = std::max(risk, 2);
        else if (precipMm > 0.0) risk = std::max(risk, 1);
    }
    if (gustKnown) {
        if (gustKmh >= 90.0) risk = std::max(risk, 3);
        else if (gustKmh >= 65.0) risk = std::max(risk, 2);
        else if (gustKmh >= 45.0) risk = std::max(risk, 1);
    }
    if (weatherCode == 96 || weatherCode == 99
        || weatherCode == 82 || weatherCode == 75)
        risk = std::max(risk, 3); // hail / violent showers / heavy snow
    else if (weatherCode == 95 || weatherCode == 65
             || weatherCode == 73 || weatherCode == 45
             || weatherCode == 48)
        risk = std::max(risk, 2); // thunder / heavy rain / snow / fog
    else if (weatherCode >= 51)
        risk = std::max(risk, 1); // drizzle and up
    switch (risk) {
    case 3: return QStringLiteral("Hazardous driving conditions");
    case 2: return QStringLiteral("Poor driving conditions");
    case 1: return QStringLiteral("Fair driving conditions");
    default: return QStringLiteral("Good driving conditions");
    }
}

QString gardeningAdvice(const QVariantList& daily) {
    std::optional<double> minLo, maxHi, maxEt0, totalPrecip;
    bool anyPrecip = false;
    double precipSum = 0.0;
    for (int i = 0; i < daily.size() && i < 2; ++i) {
        QVariantMap d = daily.at(i).toMap();
        if (hasNum(d, "lo") && (!minLo || num(d, "lo") < *minLo))
            minLo = num(d, "lo");
        if (hasNum(d, "hi") && (!maxHi || num(d, "hi") > *maxHi))
            maxHi = num(d, "hi");
        if (hasNum(d, "et0") && num(d, "et0") >= 0.0
            && (!maxEt0 || num(d, "et0") > *maxEt0))
            maxEt0 = num(d, "et0");
        if (hasNum(d, "precipSum") && num(d, "precipSum") >= 0.0) {
            anyPrecip = true;
            precipSum += num(d, "precipSum");
        }
    }
    if (!minLo && !maxHi) return QString();
    if (anyPrecip) totalPrecip = precipSum;
    if (minLo && *minLo <= 0.0)
        return QStringLiteral(
            "Frost tonight/tomorrow — cover tender plants, "
            "bring pots in");
    if (minLo && *minLo <= 3.0)
        return QStringLiteral(
            "Cold night ahead — tender plants may need cover");
    if (maxHi && *maxHi >= 35.0)
        return QStringLiteral(
            "Heat stress likely — water early morning, "
            "shade seedlings");
    if (maxEt0 && *maxEt0 >= 5.0
        && (!totalPrecip || *totalPrecip < 1.0))
        return QStringLiteral(
            "High evaporation and little rain — water deeply");
    if (totalPrecip && *totalPrecip >= 10.0)
        return QStringLiteral(
            "Plenty of rain expected — hold off watering, "
            "check drainage");
    return QStringLiteral("No frost or heat stress expected");
}

QString heatHealthCategory(double effectiveC) {
    if (!finite(effectiveC)) return QString();
    if (effectiveC < 26.7) return QStringLiteral("Low heat risk");
    if (effectiveC < 32.2) return QStringLiteral("Caution — fatigue possible with prolonged exposure");
    if (effectiveC < 40.6) return QStringLiteral("Extreme caution — heat cramps/exhaustion possible");
    if (effectiveC < 54.4) return QStringLiteral("Danger — heat exhaustion likely");
    return QStringLiteral("Extreme danger — heat stroke likely");
}

QString coldStressCategory(double effectiveC) {
    if (!finite(effectiveC)) return QString();
    if (effectiveC > -10.0) return QStringLiteral("Low cold risk");
    if (effectiveC > -18.0) return QStringLiteral("Moderate cold risk — dress warmly");
    if (effectiveC > -28.0) return QStringLiteral("High cold risk — frostbite in ~30 min on exposed skin");
    if (effectiveC > -40.0) return QStringLiteral("Very high cold risk — frostbite in ~10 min");
    return QStringLiteral("Extreme cold risk — frostbite in minutes");
}

QString windChillCategory(double windChillC) {
    if (!finite(windChillC) || windChillC > 0.0) return QString();
    if (windChillC > -10.0) return QStringLiteral("Cold");
    if (windChillC > -18.0) return QStringLiteral("Very cold");
    if (windChillC > -28.0) return QStringLiteral("Bitterly cold");
    if (windChillC > -40.0) return QStringLiteral("Dangerously cold");
    return QStringLiteral("Extreme cold");
}

QString humidityComfortBand(double humidityPct) {
    if (!finite(humidityPct) || humidityPct < 0.0
        || humidityPct > 100.0)
        return QString();
    if (humidityPct < 30.0) return QStringLiteral("Dry");
    if (humidityPct <= 50.0) return QStringLiteral("Comfortable");
    if (humidityPct <= 60.0) return QStringLiteral("Slightly humid");
    if (humidityPct <= 70.0) return QStringLiteral("Humid");
    return QStringLiteral("Very humid");
}

std::optional<double> pressureRateHpaPerHour(double deltaHpa3h) {
    if (!finite(deltaHpa3h)) return std::nullopt;
    return deltaHpa3h / 3.0;
}

QString pressureRateWord(double deltaHpa3h) {
    auto rate = pressureRateHpaPerHour(deltaHpa3h);
    if (!rate) return QString();
    if (*rate >= 0.67) return QStringLiteral("Rising rapidly");
    if (*rate >= 0.17) return QStringLiteral("Rising");
    if (*rate <= -0.67) return QStringLiteral("Falling rapidly");
    if (*rate <= -0.17) return QStringLiteral("Falling");
    return QStringLiteral("Steady");
}

std::optional<int> uvBurnMinutes(double uv) {
    if (!finite(uv) || uv < 1.0) return std::nullopt;
    return std::min(240, qRound(200.0 / uv));
}

QString sunCountdownWord(int nowMinutes, const QString& sunrise,
                         const QString& sunset) {
    auto rise = parseClockMinutes(sunrise);
    auto set = parseClockMinutes(sunset);
    if (!rise || !set || nowMinutes < 0 || nowMinutes >= 24 * 60)
        return QString();
    auto end = sunsetEndMinutes(*rise, *set);
    if (!end) return QString();
    // batch848: past midnight, before an after-midnight sunset,
    // the sun is still up -- sunset is minutes away, not sunrise.
    if (*end > 24 * 60 && nowMinutes < *set)
        return QStringLiteral("Sunset in ")
            + formatDurationMinutes(*set - nowMinutes);
    if (nowMinutes < *rise)
        return QStringLiteral("Sunrise in ")
            + formatDurationMinutes(*rise - nowMinutes);
    if (nowMinutes < *end)
        return QStringLiteral("Sunset in ")
            + formatDurationMinutes(*end - nowMinutes);
    return QStringLiteral("Sunrise tomorrow in ")
        + formatDurationMinutes(24 * 60 - nowMinutes + *rise);
}

QString moonIlluminationTrend(double ageDays) {
    constexpr double synodic = 29.53058867;
    if (!finite(ageDays) || ageDays < 0.0 || ageDays > synodic)
        return QString();
    const double phase = 2.0 * M_PI * ageDays / synodic;
    // d(illumination)/day in %: (pi/synodic)*sin(phase)*100.
    const double perDay = (M_PI / synodic) * std::sin(phase) * 100.0;
    const bool waxing = ageDays < synodic / 2.0;
    return (waxing ? QStringLiteral("Waxing")
                   : QStringLiteral("Waning"))
        + QStringLiteral(" · illumination ")
        + (perDay >= 0.0 ? QStringLiteral("+") : QString())
        + QString::number(qRound(perDay))
        + QStringLiteral("%/day (approx)");
}

namespace {
bool hourWet(const QVariantMap& h) {
    return (hasNum(h, "precip") && num(h, "precip") > 0.0)
        || (hasNum(h, "precipProb") && num(h, "precipProb") >= 50.0);
}
bool hourKnownDry(const QVariantMap& h) {
    const bool hasPrecip = hasNum(h, "precip");
    const bool hasProb = hasNum(h, "precipProb");
    if (!hasPrecip && !hasProb) return false; // unknown, not dry
    return (!hasPrecip || num(h, "precip") <= 0.0)
        && (!hasProb || num(h, "precipProb") < 30.0);
}
QString hourLabel(const QVariantMap& h) {
    return h.value(QStringLiteral("label")).toString().trimmed();
}
} // namespace

RainStop rainStopOutlook(const QVariantList& hourly) {
    RainStop out;
    if (hourly.isEmpty() || !hourWet(hourly.first().toMap()))
        return out;
    out.currentlyWet = true;
    for (int i = 1; i < hourly.size(); ++i) {
        QVariantMap h = hourly.at(i).toMap();
        if (hourKnownDry(h)) {
            out.inHours = i;
            out.label = hourLabel(h);
            break;
        }
    }
    return out;
}

DryWindow longestDryWindow(const QVariantList& hourly) {
    DryWindow out;
    int run = 0;
    QString runFrom;
    for (int i = 0; i < hourly.size(); ++i) {
        QVariantMap h = hourly.at(i).toMap();
        if (hourKnownDry(h)) {
            if (run == 0) runFrom = hourLabel(h);
            ++run;
            if (run > out.hours) {
                out.hours = run;
                out.fromLabel = runFrom;
                out.untilLabel = hourLabel(h);
            }
        } else {
            run = 0;
        }
    }
    return out;
}

MorningOutlook morningDewFrostOutlook(const QVariantList& hourly) {
    MorningOutlook out;
    std::optional<double> spreadAtMin;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        auto mins = parseClockMinutes(hourLabel(h));
        if (!mins || *mins < 3 * 60 || *mins > 8 * 60) continue;
        if (!hasNum(h, "temp")) continue;
        const double t = num(h, "temp");
        if (!out.minTempC || t < *out.minTempC) {
            out.minTempC = t;
            out.minLabel = hourLabel(h);
            spreadAtMin = hasNum(h, "dewPoint")
                ? std::optional<double>(t - num(h, "dewPoint"))
                : std::nullopt;
        }
    }
    if (!out.minTempC) return out;
    if (*out.minTempC <= 0.0)
        out.word = QStringLiteral("Frost likely in the early morning");
    else if (*out.minTempC <= 2.0)
        out.word = QStringLiteral("Frost possible in the early morning");
    else if (spreadAtMin && *spreadAtMin <= 2.0)
        out.word = QStringLiteral("Heavy dew likely in the early morning");
    else
        out.word = QStringLiteral("No early-morning frost expected");
    return out;
}

WeekendOutlook weekendOutlook(const QVariantList& daily) {
    WeekendOutlook out;
    int first = -1;
    for (int i = 0; i < daily.size(); ++i) {
        QDate date = QDate::fromString(
            daily.at(i).toMap()
                .value(QStringLiteral("date")).toString(),
            QStringLiteral("yyyy-MM-dd"));
        if (date.isValid() && date.dayOfWeek() >= 6) {
            first = i;
            break;
        }
    }
    if (first < 0) return out;
    double hiSum = 0.0, loSum = 0.0, precipSum = 0.0;
    int hiN = 0, loN = 0;
    bool anyPrecip = false;
    QStringList names;
    for (int i = first; i < daily.size() && out.days < 2; ++i) {
        QVariantMap d = daily.at(i).toMap();
        QDate date = QDate::fromString(
            d.value(QStringLiteral("date")).toString(),
            QStringLiteral("yyyy-MM-dd"));
        if (!date.isValid() || date.dayOfWeek() < 6) break;
        ++out.days;
        names << date.toString(QStringLiteral("ddd"));
        if (hasNum(d, "hi")) { hiSum += num(d, "hi"); ++hiN; }
        if (hasNum(d, "lo")) { loSum += num(d, "lo"); ++loN; }
        if (hasNum(d, "precipSum") && num(d, "precipSum") >= 0.0) {
            anyPrecip = true;
            precipSum += num(d, "precipSum");
        }
        if (hasNum(d, "precipProb") && num(d, "precipProb") >= 0.0)
            out.maxPrecipProb = std::max(
                out.maxPrecipProb, qRound(num(d, "precipProb")));
        if (date.dayOfWeek() == 7) break; // Sunday ends the weekend
    }
    out.label = names.join(QStringLiteral("–"));
    if (hiN > 0) out.avgHiC = hiSum / hiN;
    if (loN > 0) out.avgLoC = loSum / loN;
    if (anyPrecip) out.totalPrecipMm = precipSum;
    if (out.maxPrecipProb >= 0 || anyPrecip) {
        if (out.maxPrecipProb >= 70
            || (anyPrecip && precipSum >= 10.0))
            out.word = QStringLiteral("Wet weekend likely");
        else if (out.maxPrecipProb >= 40
                 || (anyPrecip && precipSum >= 2.0))
            out.word = QStringLiteral("Mixed weekend — some rain possible");
        else
            out.word = QStringLiteral("Dry weekend likely");
    }
    return out;
}

std::optional<int> daylightChangeMinutes(const QVariantList& daily) {
    if (daily.size() < 2) return std::nullopt;
    auto span = [](const QVariantMap& d) -> std::optional<double> {
        if (hasNum(d, "daylightHours") && num(d, "daylightHours") > 0.0)
            return num(d, "daylightHours") * 60.0;
        auto mins = daylightMinutes(
            d.value(QStringLiteral("sunrise")).toString(),
            d.value(QStringLiteral("sunset")).toString());
        if (mins) return double(*mins);
        return std::nullopt;
    };
    auto today = span(daily.at(0).toMap());
    auto tomorrow = span(daily.at(1).toMap());
    if (!today || !tomorrow) return std::nullopt;
    return qRound(*tomorrow - *today);
}

WarmRank todayWarmRank(const QVariantList& daily) {
    WarmRank out;
    if (daily.isEmpty() || !hasNum(daily.first().toMap(), "hi"))
        return out;
    const double todayHi = num(daily.first().toMap(), "hi");
    int warmer = 0;
    for (const QVariant& v : daily) {
        QVariantMap d = v.toMap();
        if (!hasNum(d, "hi")) continue;
        ++out.total;
        if (num(d, "hi") > todayHi) ++warmer;
    }
    if (out.total < 2) return WarmRank{};
    out.rank = warmer + 1;
    return out;
}


// --- Depth batch 4 ---------------------------------------------------
FeelsBreakdown feelsLikeBreakdown(double tempC, double feelsC,
                                  double humidityPct, double windKmh) {
    FeelsBreakdown out;
    if (!finite(tempC) || !finite(feelsC)) return out;
    out.deltaC = feelsC - tempC;
    double d = *out.deltaC;
    if (std::abs(d) < 1.0)
        out.explain = QStringLiteral("Feels close to the actual temperature");
    else if (d > 0) {
        if (finite(humidityPct) && humidityPct >= 60.0)
            out.explain = QStringLiteral("Humidity makes it feel warmer than the actual temperature");
        else if (finite(windKmh) && windKmh < 10.0)
            out.explain = QStringLiteral("Still air and sun warmth make it feel warmer than actual");
        else
            out.explain = QStringLiteral("Feels warmer than the actual temperature");
    } else {
        if (finite(windKmh) && windKmh >= 15.0)
            out.explain = QStringLiteral("Wind makes it feel colder than the actual temperature");
        else
            out.explain = QStringLiteral("Feels colder than the actual temperature");
    }
    return out;
}
WindDistribution windDirectionDistribution(const QVariantList& hourly) {
    WindDistribution out;
    static const char* names[8] = {"N","NE","E","SE","S","SW","W","NW"};
    int counts[8] = {0};
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        if (!hasNum(h, "windDir")) continue;
        double deg = std::fmod(num(h,"windDir"), 360.0);
        if (deg < 0) deg += 360.0;
        int sector = int(std::floor((deg + 22.5) / 45.0)) % 8;
        counts[sector]++; out.hours++;
    }
    if (out.hours < 4) return WindDistribution{};
    int best = 0;
    for (int i = 1; i < 8; ++i) if (counts[i] > counts[best]) best = i;
    out.dominant = QString::fromLatin1(names[best]);
    out.sharePct = qRound(100.0 * counts[best] / out.hours);
    QStringList parts;
    // top sectors in count order, only those present
    int idx[8] = {0,1,2,3,4,5,6,7};
    std::sort(idx, idx+8, [&](int a,int b){return counts[a]>counts[b];});
    for (int k = 0; k < 3 && counts[idx[k]] > 0; ++k)
        parts << QStringLiteral("%1 %2%").arg(names[idx[k]])
                     .arg(qRound(100.0*counts[idx[k]]/out.hours));
    out.text = parts.join(QStringLiteral(" · "));
    return out;
}
QString precipTypeTimeline(const QVariantList& hourly) {
    bool anyField = false;
    struct Seg { QString label; QString type; };
    QVector<Seg> segs;
    for (const QVariant& v : hourly) {
        QVariantMap h = v.toMap();
        bool has = hasNum(h,"rain") || hasNum(h,"showers") || hasNum(h,"snowfall");
        if (!has) continue;
        anyField = true;
        double rain = hasNum(h,"rain") ? num(h,"rain") : 0.0;
        double showers = hasNum(h,"showers") ? num(h,"showers") : 0.0;
        double snow = hasNum(h,"snowfall") ? num(h,"snowfall") : 0.0;
        QString type;
        if (snow > 0 && snow >= rain && snow >= showers) type = QStringLiteral("snow");
        else if (showers > 0 && showers >= rain) type = QStringLiteral("showers");
        else if (rain > 0) type = QStringLiteral("rain");
        if (type.isEmpty()) continue;
        QString label = h.value(QStringLiteral("label")).toString();
        if (!segs.isEmpty() && segs.last().type == type) continue;
        segs << Seg{label, type};
        if (segs.size() >= 6) break;
    }
    if (!anyField) return QString();
    if (segs.isEmpty()) return QStringLiteral("Dry for the next 24 h (forecast)");
    QStringList parts;
    for (const Seg& sg : segs)
        parts << (sg.label.isEmpty() ? sg.type
                                     : sg.label + QLatin1Char(' ') + sg.type);
    return parts.join(QStringLiteral(" · "));
}
SnowIceOutlook snowIceOutlook(const QVariantList& hourly) {
    SnowIceOutlook out;
    bool anySnow=false, anyDepth=false, anyTemp=false;
    double snow=0, depth=0;
    for (const QVariant& v : hourly) {
        QVariantMap h=v.toMap();
        if (hasNum(h,"snowfall")) { anySnow=true; snow+=std::max(0.0,num(h,"snowfall")); }
        if (hasNum(h,"snowDepthCm")) { anyDepth=true; depth=std::max(depth,num(h,"snowDepthCm")); }
        if (hasNum(h,"temp")) {
            anyTemp=true;
            int code = hasNum(h,"code") ? qRound(num(h,"code")) : -1;
            bool freezingPrecip = code==56||code==57||code==66||code==67;
            bool wet = (hasNum(h,"precip") && num(h,"precip")>0)
                    || (hasNum(h,"rain") && num(h,"rain")>0);
            if (freezingPrecip || (num(h,"temp")<=0.5 && wet)) out.icyHours++;
        }
    }
    if (!anySnow && !anyDepth && !anyTemp) return out;
    if (anySnow) out.snowCm=snow;
    if (anyDepth) out.depthCm=depth;
    if (out.icyHours>0)
        out.word = QStringLiteral("Ice risk: %1 icy/freezing hour(s) in the next 24 h (derived)").arg(out.icyHours);
    else if (anySnow && snow>=5.0)
        out.word = QStringLiteral("Snowy: %1 cm forecast in 24 h (derived)").arg(QString::number(snow,'f',1));
    else if (anySnow && snow>0)
        out.word = QStringLiteral("Light snow possible (%1 cm in 24 h, derived)").arg(QString::number(snow,'f',1));
    else if (anyDepth && depth>0)
        out.word = QStringLiteral("Snow on the ground up to %1 cm (forecast depth)").arg(QString::number(depth,'f',1));
    else if (anySnow)
        out.word = QStringLiteral("No snow or ice expected in the next 24 h (derived)");
    return out;
}
StormOutlook thunderstormOutlook(const QVariantList& hourly) {
    StormOutlook out;
    bool anyCape=false; double peak=0; int thunderHours=0;
    double maxProb=-1, totalPrecip=0; bool anyPrecip=false;
    for (const QVariant& v: hourly) {
        QVariantMap h=v.toMap();
        if (hasNum(h,"cape")) { anyCape=true; peak=std::max(peak,num(h,"cape")); }
        int code = hasNum(h,"code") ? qRound(num(h,"code")) : -1;
        if (code==95||code==96||code==99) thunderHours++;
        if (hasNum(h,"precipProb")) maxProb=std::max(maxProb,num(h,"precipProb"));
        if (hasNum(h,"precip")) { anyPrecip=true; totalPrecip+=std::max(0.0,num(h,"precip")); }
    }
    if (!anyCape && thunderHours==0) return out;
    int score=0;
    if (peak>=2500) score+=3; else if (peak>=1000) score+=2; else if (peak>=500) score+=1;
    if (thunderHours>0) score+=3;
    if (maxProb>=70) score+=1;
    if (anyPrecip && totalPrecip>=5) score+=1;
    out.risk = score>=5 ? QStringLiteral("High")
             : score>=3 ? QStringLiteral("Moderate")
             : score>=1 ? QStringLiteral("Low") : QStringLiteral("Minimal");
    out.word = QStringLiteral("%1 thunderstorm risk (derived%2%3)")
        .arg(out.risk)
        .arg(anyCape ? QStringLiteral(" from CAPE %1 J/kg").arg(qRound(peak))
                     : QString())
        .arg(thunderHours>0 ? QStringLiteral(", thunder in forecast") : QString());
    return out;
}
FogRefined fogRefinedOutlook(const QVariantList& hourly) {
    FogRefined out; bool any=false;
    for (const QVariant& v: hourly) {
        QVariantMap h=v.toMap();
        if (!hasNum(h,"visibilityKm") || num(h,"visibilityKm")<0) continue;
        any=true;
        if (num(h,"visibilityKm")<5.0) out.lowVisHours++;
        if (num(h,"visibilityKm")<1.0) out.denseHours++;
    }
    if (!any) return FogRefined{};
    if (out.denseHours>0)
        out.advice = QStringLiteral("Dense fog in %1 h of the next 24 — slow down, use fog lights (derived)").arg(out.denseHours);
    else if (out.lowVisHours>0)
        out.advice = QStringLiteral("Reduced visibility in %1 h of the next 24 — take care driving (derived)").arg(out.lowVisHours);
    else
        out.advice = QStringLiteral("No foggy hours in the next 24 (derived from forecast visibility)");
    return out;
}
QString aqiHealthAdvice(double usAqi) {
    if (!finite(usAqi) || usAqi<0) return QString();
    if (usAqi<=50) return QStringLiteral("Air is good — outdoor exercise is fine for most people");
    if (usAqi<=100) return QStringLiteral("Moderate air — unusually sensitive people should watch symptoms");
    if (usAqi<=150) return QStringLiteral("Unhealthy for sensitive groups — shorten intense outdoor exertion");
    if (usAqi<=200) return QStringLiteral("Unhealthy — reduce prolonged outdoor exertion, consider a mask outdoors");
    if (usAqi<=300) return QStringLiteral("Very unhealthy — avoid outdoor exertion, keep windows closed");
    return QStringLiteral("Hazardous — stay indoors and avoid outdoor exertion");
}
UvRefined uvRefinedOutlook(const QVariantList& hourly) {
    UvRefined out; bool any=false; int stretch=0;
    for (const QVariant& v: hourly) {
        QVariantMap h=v.toMap();
        if (!hasNum(h,"uv") || num(h,"uv")<0) { stretch=0; continue; }
        any=true; double uv=num(h,"uv");
        if (uv>=3) { out.hours3++; stretch++; out.longestStretch3=std::max(out.longestStretch3,stretch); }
        else stretch=0;
        if (uv>=6) out.hours6++;
        if (uv>=8) out.hours8++;
    }
    if (!any) return UvRefined{};
    if (out.hours8>0) out.advice=QStringLiteral("Very high UV for %1 h — shade, cover up, reapply sunscreen every 2 h").arg(out.hours8);
    else if (out.hours6>0) out.advice=QStringLiteral("High UV for %1 h — sunscreen and shade at midday").arg(out.hours6);
    else if (out.hours3>0) out.advice=QStringLiteral("Moderate UV for %1 h — sunscreen if outdoors for long").arg(out.hours3);
    else out.advice=QStringLiteral("Low UV all day in the forecast");
    return out;
}
TempAnomaly temperatureAnomaly(const QVariantList& daily) {
    TempAnomaly out;
    if (daily.size()<4 || !hasNum(daily.first().toMap(),"hi")) return out;
    double today=num(daily.first().toMap(),"hi"); double sum=0; int n=0;
    for (int i=1;i<daily.size();++i) { QVariantMap d=daily.at(i).toMap();
        if (hasNum(d,"hi")) { sum+=num(d,"hi"); n++; } }
    if (n<3) return out;
    out.deltaC = today - sum/n;
    double d=*out.deltaC;
    out.word = d>=3 ? QStringLiteral("Much warmer than the rest of the forecast")
             : d>=1 ? QStringLiteral("Warmer than the rest of the forecast")
             : d<=-3 ? QStringLiteral("Much cooler than the rest of the forecast")
             : d<=-1 ? QStringLiteral("Cooler than the rest of the forecast")
                     : QStringLiteral("Close to the forecast average");
    return out;
}
QString forecastExtremesText(const QVariantList& daily) {
    if (daily.size()<3) return QString();
    QString hotDay, coldDay, wetDay; double hot=-1e9,cold=1e9,wet=-1;
    for (const QVariant& v: daily) { QVariantMap d=v.toMap();
        QString day=d.value(QStringLiteral("day")).toString();
        if (day.isEmpty()) day=d.value(QStringLiteral("date")).toString();
        if (hasNum(d,"hi") && num(d,"hi")>hot) { hot=num(d,"hi"); hotDay=day; }
        if (hasNum(d,"lo") && num(d,"lo")<cold) { cold=num(d,"lo"); coldDay=day; }
        if (hasNum(d,"precipSum") && num(d,"precipSum")>wet) { wet=num(d,"precipSum"); wetDay=day; }
    }
    QStringList parts;
    if (!hotDay.isEmpty()) parts<<QStringLiteral("warmest %1 (%2°C high)").arg(hotDay).arg(qRound(hot));
    if (!coldDay.isEmpty()) parts<<QStringLiteral("coldest night %1 (%2°C low)").arg(coldDay).arg(qRound(cold));
    if (!wetDay.isEmpty() && wet>0) parts<<QStringLiteral("wettest %1 (%2 mm)").arg(wetDay).arg(QString::number(wet,'f',1));
    if (parts.isEmpty()) return QString();
    return parts.join(QStringLiteral(" · "))
        + QStringLiteral(" — within this forecast only, not records");
}
CommuteOutlook commuteOutlook(const QVariantList& hourly) {
    CommuteOutlook out;
    auto window=[&](int from,int to)->QString{
        double tSum=0; int tN=0; double maxProb=-1, maxGust=-1;
        for (const QVariant& v: hourly) { QVariantMap h=v.toMap();
            int hour=-1;
            if (hasNum(h,"hour")) hour=qRound(num(h,"hour"));
            else { auto m=parseClockMinutes(h.value(QStringLiteral("label")).toString());
                   if (m) hour=*m/60; }
            if (hour<from||hour>to) continue;
            if (hasNum(h,"temp")) { tSum+=num(h,"temp"); tN++; }
            if (hasNum(h,"precipProb")) maxProb=std::max(maxProb,num(h,"precipProb"));
            if (hasNum(h,"gust")) maxGust=std::max(maxGust,num(h,"gust"));
        }
        if (tN==0) return QString();
        QString s=QStringLiteral("%1°C avg").arg(qRound(tSum/tN));
        if (maxProb>=0) s+=QStringLiteral(", %1% precip chance").arg(qRound(maxProb));
        if (maxGust>=0) s+=QStringLiteral(", gusts %1 km/h").arg(qRound(maxGust));
        if (maxProb>=60) s+=QStringLiteral(" — wet commute likely");
        else if (maxGust>=50) s+=QStringLiteral(" — gusty commute");
        else if (maxProb>=0 && maxProb<30) s+=QStringLiteral(" — mostly dry");
        return s;
    };
    out.morning=window(7,9); out.evening=window(17,19);
    return out;
}
QString petCareHint(double feelsC, double humidityPct, double precipProbPeak, double uvPeak) {
    if (!finite(feelsC)) return QString();
    if (feelsC>=32) return QStringLiteral("Pets: heat risk — shade, water, avoid midday walks, never leave in a car (heuristic)");
    if (feelsC>=27) return QStringLiteral("Pets: warm — walk early/late, carry water, check hot pavement (heuristic)");
    if (feelsC<=-5) return QStringLiteral("Pets: bitter cold — short walks, protect paws from ice/salt (heuristic)");
    if (feelsC<=2) return QStringLiteral("Pets: cold — shorter walks for small/short-haired pets (heuristic)");
    if (finite(precipProbPeak) && precipProbPeak>=60)
        return QStringLiteral("Pets: rain likely — towel ready, shorter walk (heuristic)");
    if (finite(uvPeak) && uvPeak>=8)
        return QStringLiteral("Pets: strong sun — shade and water outdoors (heuristic)");
    if (finite(humidityPct) && humidityPct>=85 && feelsC>=24)
        return QStringLiteral("Pets: muggy — watch for overheating on walks (heuristic)");
    return QStringLiteral("Pets: comfortable for normal walks (heuristic)");
}
QString plantCareHint(const QVariantList& daily) {
    if (daily.isEmpty()) return QString();
    QVariantMap today=daily.first().toMap();
    bool hasLo=hasNum(today,"lo"), hasHi=hasNum(today,"hi");
    if (!hasLo && !hasHi && !hasNum(today,"et0") && !hasNum(today,"precipSum"))
        return QString();
    if (hasLo && num(today,"lo")<=1.0)
        return QStringLiteral("Plants: frost tonight — bring pots in / cover tender plants (heuristic)");
    if (hasHi && num(today,"hi")>=35.0)
        return QStringLiteral("Plants: heat — water early morning, shade pots (heuristic)");
    if (hasNum(today,"precipSum") && num(today,"precipSum")>=5.0)
        return QStringLiteral("Plants: rain expected — skip watering, check drainage (heuristic)");
    if (hasNum(today,"et0") && num(today,"et0")>=5.0)
        return QStringLiteral("Plants: high water demand (ET0) — water deeply (heuristic)");
    if (hasNum(today,"et0") && num(today,"et0")<1.5)
        return QStringLiteral("Plants: low water demand today — light watering (heuristic)");
    return QStringLiteral("Plants: normal watering today (heuristic)");
}
std::optional<double> solarKwhPerKwp(double radiationTotalWhM2) {
    if (!finite(radiationTotalWhM2) || radiationTotalWhM2<=0) return std::nullopt;
    // Rough: 1 kWp yields ~0.80 x irradiation in kWh/m2 (performance ratio).
    return radiationTotalWhM2/1000.0*0.80;
}
QString clothingLayers(double feelsC, double windKmh, double precipProbPeak) {
    if (!finite(feelsC)) return QString();
    QString base;
    if (feelsC>=28) base=QStringLiteral("1 light layer");
    else if (feelsC>=21) base=QStringLiteral("1 layer, light overshirt optional");
    else if (feelsC>=15) base=QStringLiteral("2 layers (tee + light jacket)");
    else if (feelsC>=8) base=QStringLiteral("2–3 layers (base + sweater + jacket)");
    else if (feelsC>=0) base=QStringLiteral("3 layers (thermal base + insulation + coat)");
    else base=QStringLiteral("3+ layers (thermal base + heavy insulation + windproof coat, hat/gloves)");
    if (finite(windKmh) && windKmh>=30) base+=QStringLiteral(" · windproof outer");
    if (finite(precipProbPeak) && precipProbPeak>=50) base+=QStringLiteral(" · waterproof outer");
    return base+QStringLiteral(" (derived heuristic)");
}
QString umbrellaAdvice(double peakProb, double totalMm, double gustKmh) {
    if (!finite(peakProb) || peakProb<0) return QString();
    bool gusty = finite(gustKmh) && gustKmh>=40;
    if (peakProb>=70 || (finite(totalMm)&&totalMm>=5))
        return gusty ? QStringLiteral("Take a sturdy umbrella / raincoat — rain likely and gusty")
                     : QStringLiteral("Take an umbrella — rain likely");
    if (peakProb>=40)
        return gusty ? QStringLiteral("Pack a raincoat — showers possible and gusty for umbrellas")
                     : QStringLiteral("Pack a small umbrella — showers possible");
    if (peakProb>=20) return QStringLiteral("Umbrella optional — slight rain chance");
    return QStringLiteral("Leave the umbrella — rain unlikely");
}

Staleness stalenessTier(qint64 fetchedAtEpoch, qint64 nowEpoch) {
    if (fetchedAtEpoch <= 0) return Staleness::VeryStale;
    const qint64 age = std::max<qint64>(0, nowEpoch - fetchedAtEpoch);
    if (age < 30 * 60) return Staleness::Fresh;
    if (age < 3 * 3600) return Staleness::Aging;
    if (age < 24 * 3600) return Staleness::Stale;
    return Staleness::VeryStale;
}

QString cacheAgeLabel(qint64 fetchedAtEpoch, qint64 nowEpoch) {
    if (fetchedAtEpoch <= 0) return QString();
    const qint64 age = std::max<qint64>(0, nowEpoch - fetchedAtEpoch);
    if (age < 60) return QStringLiteral("just now");
    if (age < 3600)
        return QStringLiteral("%1 min ago").arg(age / 60);
    if (age < 24 * 3600)
        return QStringLiteral("%1 h ago").arg(age / 3600);
    return QStringLiteral("%1 d ago").arg(age / (24 * 3600));
}

} // namespace weatherderived
