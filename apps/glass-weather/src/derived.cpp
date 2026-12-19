#include "derived.h"
#include <QVariantMap>
#include <algorithm>
#include <cmath>

namespace weatherderived {
namespace {

bool finite(double v) { return std::isfinite(v); }
bool validHumidity(double rh) { return finite(rh) && rh > 0.0 && rh <= 100.0; }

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
    if (!finite(tempC) || !validHumidity(humidityPct)) return std::nullopt;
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
    return (hi - 32.0) * 5.0 / 9.0;
}

std::optional<double> windChillC(double tempC, double windKmh) {
    if (!finite(tempC) || !finite(windKmh)) return std::nullopt;
    if (tempC > 10.0 || windKmh <= 4.8) return std::nullopt;
    const double v = std::pow(windKmh, 0.16);
    return 13.12 + 0.6215 * tempC - 11.37 * v + 0.3965 * tempC * v;
}

std::optional<double> dewPointC(double tempC, double humidityPct) {
    if (!finite(tempC) || !validHumidity(humidityPct)) return std::nullopt;
    constexpr double a = 17.27, b = 237.7;
    const double alpha = (a * tempC) / (b + tempC)
        + std::log(humidityPct / 100.0);
    return (b * alpha) / (a - alpha);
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
    if (!finite(tempC) || !validHumidity(humidityPct)) return std::nullopt;
    // Saturation vapour pressure (hPa, Magnus over water), then the
    // ideal-gas conversion to g/m³.
    const double es = 6.112 * std::exp((17.67 * tempC) / (tempC + 243.5));
    return 216.7 * (humidityPct / 100.0 * es) / (tempC + 273.15);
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

std::optional<int> daylightMinutes(const QString& sunrise,
                                   const QString& sunset) {
    auto rise = parseClockMinutes(sunrise);
    auto set = parseClockMinutes(sunset);
    if (!rise || !set || *set <= *rise) return std::nullopt;
    return *set - *rise;
}

QString solarNoon(const QString& sunrise, const QString& sunset) {
    auto rise = parseClockMinutes(sunrise);
    auto set = parseClockMinutes(sunset);
    if (!rise || !set || *set <= *rise) return QString();
    const int mid = (*rise + *set) / 2;
    return QStringLiteral("%1:%2")
        .arg(mid / 60, 2, 10, QLatin1Char('0'))
        .arg(mid % 60, 2, 10, QLatin1Char('0'));
}

std::optional<double> sunProgress(int nowMinutes,
                                  const QString& sunrise,
                                  const QString& sunset) {
    auto rise = parseClockMinutes(sunrise);
    auto set = parseClockMinutes(sunset);
    if (!rise || !set || *set <= *rise) return std::nullopt;
    const double f = double(nowMinutes - *rise) / double(*set - *rise);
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
    int nHi = 0, nLo = 0;
    bool anyPrecip = false;
    double bestHi = 0.0, bestLo = 0.0, bestPrecip = -1.0;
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
    std::optional<double> selectedTemp;
    if (selectedIndex >= 0 && selectedIndex < places.size()) {
        QVariantMap sel = places.at(selectedIndex).toMap();
        if (sel.value(QStringLiteral("hasData")).toBool()
            && hasNum(sel, "temp"))
            selectedTemp = num(sel, "temp");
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
        }
        rows << row;
    }
    return rows;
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
