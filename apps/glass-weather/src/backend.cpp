#include "backend.h"
#include "astro.h"
#include "bodylimit.h"
#include "derived.h"
#include "location.h"
#include "maptiles.h"
#include "glasswallpaper.h"
#include "placeorder.h"
#include "summary.h"
#include <algorithm>
#include <functional>
#include <QClipboard>
#include <QDate>
#include <QGuiApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDebug>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QSettings>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// Consumer contract (security batch796): name/region and alert
// title/detail/when/source carry remote text verbatim (Open-Meteo
// geocoding, BigDataCloud reverse geocode, NWS event/headline/
// description/instruction/senderName) and persist in places.json.
// Every QML sink for them (and search/location/map notes, error)
// must pin textFormat: Text.PlainText -- never AutoText, which
// would parse an <img src=...> value as markup and fetch it.
// Place map keys (numeric values are metric; display converts for
// °F and the chosen wind/pressure units, src/units.*):
//   name, nickname (optional, user rename), region, lat, lon,
//   hasData, stale
//   temp, feels, hi, lo            (°C, doubles)
//   condition, code, kind, isDay   (kind drives the drawn glyph)
//   humidity, cloudCover           (%)
//   wind, gusts, windDir, windCompass
//   pressure (hPa), precip (mm, last hour), dewPoint (°C, current hour)
//   visibility (km, current hour; -1 when the API omits it)
//   uvMax (today), sunrise, sunset ("HH:mm" place-local)
//   timezone, elevation (m), updated ("yyyy-MM-dd HH:mm" place-local)
//   hourly: [{label, temp, code, kind, condition, precipProb, isDay}]
//   daily:  [{day, date, hi, lo, code, kind, condition, precipProb,
//             precipSum, uvMax, sunrise, sunset, windMax}]
//   alerts: [{id, severity, title, detail, when, source, official}]
//             severity: extreme|severe|warning|watch|advisory;
//             official=true only for National Weather Service alerts,
//             derived Open-Meteo threshold alerts are official=false.
//   alertsNote, alertsChecked (source status, shown under the banner)
//   isCurrentLocation, locationAccuracy (m; 0 = unknown, IP fixes),
//   locationUpdated, locationSource ("system" | "ip" approximate),
//   locationStale (true for a restored fix until it is re-found)
//   pinned (optional; pinned places sort to the sidebar top)
//   fetchedAt (epoch seconds of the last successful fetch; the
//     honest cache age, distinct from the place-local "updated")
//   Derived at fetch time (src/derived.*, present only when the
//     formula's domain covers the measurements — removed, never
//     zero-filled, when it does not): heatIndex, windChill,
//     wetBulb, absHumidity (g/m3), feelsDriver, dewComfort,
//     beaufort + beaufortLabel, uvCategory + uvAdvice,
//     visibilityWord, cloudWord, pressureTrend3h (hPa) +
//     pressureTrendWord, daylightMinutes, solarNoon,
//     precipPeakProb/precipPeakLabel/precipFirstLikely/
//     precipNext24Mm/precipWetHours, weekWarmestDay/weekColdestDay/
//     weekWettestDay/weekAvgHi/weekAvgLo/weekPrecipMm.
//   hourly entries also carry precip (mm), feels (°C), humidity (%),
//     uv (-1 when omitted), wind/gust (km/h), windDir (°),
//     dewPoint (°C), visibilityKm (-1 when omitted).
//   Computed at fetch time (src/astro.*, place-local, labelled
//     approximate in the UI): civil/nautical/astro dawn+dusk,
//     goldenMorning/Evening, blueMorning/Evening, polarState
//     ("" | polar-day | polar-night), nightKind, moonName,
//     moonIllum (%), moonAge (days), moonrise/moonset (absent
//     when the moon does not rise/set that day), moonNote,
//     nextFullMoon/nextNewMoon (approx dates).
//   Hourly outlooks (src/derived.*): uvPeak/uvPeakLabel/
//     uvProtectFrom/uvProtectUntil, tempMin24/tempMax24 (+labels),
//     feelsMin24/feelsMax24, gustPeak24 (+label/compass),
//     fogRisk, frostRisk, rainStartLabel/rainStartInHours.
//   pollenType/pollenValue/pollenCategory from the air-quality
//     call (CAMS, Europe only; absent elsewhere, never "none").
//   Second depth batch: current rain/showers/snowfall (mm, mm, cm)
//     + surfacePressure (hPa); hourly entries also carry cloud (%),
//     pressure (hPa msl), rain/showers/snowfall, cloudLow/Mid/High,
//     freezingLevel (m), cape (J/kg), radiation (W/m2) — each key
//     present only when the API reported it; daily entries also
//     carry gustMax, snowSum, feelsHi/feelsLo, meanTemp,
//     sunshineHours, daylightHours, rainSum, showersSum,
//     precipHours, windDirDominant, et0 (mm/day). Derived/stamped:
//     humidex(+Category), vpdKpa/vpdWord, frostPoint, gustFactor/
//     gustiness, densityAltitudeM, diurnalRange/Word,
//     sunshineFraction, cloudLayerWord, tempTrendWord/delta3/6,
//     humidity/pressure/cloud outlook ranges, precip-type totals,
//     capePeak(+label/category), freezingMin/Max/Word,
//     radiationPeak/total, bestWindowFrom/Until/Score/Word,
//     clothingAdvice, weekWindiest/SunniestDay, weekSnowCm,
//     weekAvgDiurnal, tomorrowHiDelta/LoDelta, moonDistanceWord.
//     Air-quality call also stamps ozone/no2/so2/co/dust (ug/m3),
//     dominantPollutant(+Value/Ratio vs WHO guideline),
//     europeanAqiCategory, pollenPeakType/Value/Label (next 24 h).
//   Third depth batch (derived heuristics, labelled as such):
//     runScore/Word, cycleScore/Word, laundryScore/Word,
//     starScore/Word, drivingRisk, gardenAdvice, heatHealth,
//     coldStress, windChillCategory, humidityBand, pressureRate
//     (hPa/h), uvBurnMinutes (rough fair-skin estimate at peak
//     UV), rainNow/rainStopInHours/rainStopLabel, dryWindowHours/
//     From/Until, morningMinTemp/Label/Word, weekendLabel/
//     AvgHi/AvgLo/PrecipMm/MaxProb/Word, daylightChangeMinutes,
//     warmRank/warmRankTotal, moonTrend.
//   Fourth depth batch: hourly snow_depth (m -> snowDepthCm per
//     hour) + hour-of-day; stamped feelsDelta/feelsExplain,
//     windDist*, precipTimeline, snowDepthMaxCm, snowIceWord,
//     stormRisk/Word, fogAdvice/lowVisHours, uvHours3/6/8 +
//     uvAdviceRefined, tempAnomaly(+Word), forecastExtremes,
//     commuteMorning/Evening, petHint, plantHint, solarKwhPerKwp,
//     clothingLayers, umbrellaAdvice; AQ stamps aqiAdvice; user
//     note (setPlaceNote) persists beside nickname.
namespace {
// WMO weather codes as returned by Open-Meteo.
QString conditionFor(int code) {
    switch (code) {
    case 0: return QStringLiteral("Clear sky");
    case 1: return QStringLiteral("Mainly clear");
    case 2: return QStringLiteral("Partly cloudy");
    case 3: return QStringLiteral("Overcast");
    case 45: case 48: return QStringLiteral("Fog");
    case 51: case 53: case 55: return QStringLiteral("Drizzle");
    case 56: case 57: return QStringLiteral("Freezing drizzle");
    case 61: return QStringLiteral("Light rain");
    case 63: return QStringLiteral("Rain");
    case 65: return QStringLiteral("Heavy rain");
    case 66: case 67: return QStringLiteral("Freezing rain");
    case 71: return QStringLiteral("Light snow");
    case 73: return QStringLiteral("Snow");
    case 75: return QStringLiteral("Heavy snow");
    case 77: return QStringLiteral("Snow grains");
    case 80: return QStringLiteral("Light rain showers");
    case 81: return QStringLiteral("Rain showers");
    case 82: return QStringLiteral("Violent rain showers");
    case 85: case 86: return QStringLiteral("Snow showers");
    case 95: return QStringLiteral("Thunderstorm");
    case 96: case 99: return QStringLiteral("Thunderstorm with hail");
    default: return QStringLiteral("Unknown conditions");
    }
}
// Glyph family for the QML-drawn weather icon.
QString kindFor(int code) {
    switch (code) {
    case 0: case 1: return QStringLiteral("clear");
    case 2: return QStringLiteral("partly");
    case 3: return QStringLiteral("cloud");
    case 45: case 48: return QStringLiteral("fog");
    case 51: case 53: case 55: case 56: case 57:
        return QStringLiteral("drizzle");
    case 61: case 63: case 65: case 66: case 67:
    case 80: case 81: case 82: return QStringLiteral("rain");
    case 71: case 73: case 75: case 77: case 85: case 86:
        return QStringLiteral("snow");
    case 95: case 96: case 99: return QStringLiteral("thunder");
    default: return QStringLiteral("unknown");
    }
}
QString compassFor(double deg) {
    return weatherderived::compass16(deg);
}
// Temperature in the user's unit for baked alert text (alerts are
// formatted at fetch time, like the wind/precip unit text).
QString alertTemp(double celsius, bool fahrenheit) {
    double v = fahrenheit ? celsius * 9.0 / 5.0 + 32.0 : celsius;
    return QString::number(qRound(v))
        + (fahrenheit ? QStringLiteral("°F") : QStringLiteral("°C"));
}
// "2026-12-18T06:58" -> "06:58"
QString timeOf(const QString& iso) {
    int t = iso.indexOf(QLatin1Char('T'));
    return t >= 0 ? iso.mid(t + 1, 5) : iso;
}
double at(const QJsonArray& a, int i, double fallback = 0.0) {
    return i >= 0 && i < a.size() && !a.at(i).isNull()
        ? a.at(i).toDouble() : fallback;
}
// Clean, honest failure text: Qt's errorString() embeds the full URL,
// and a 429 is a rate limit, not "you are offline".
QString failureText(QNetworkReply* reply) {
    int status = reply->attribute(
        QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429) {
        QString retry = QString::fromLatin1(
            reply->rawHeader(QByteArrayLiteral("Retry-After"))).trimmed();
        // Humanise Retry-After (batch3 click: raw "wait 39878 s").
        QString wait;
        bool ok = false;
        const qlonglong secs = retry.toLongLong(&ok);
        if (ok && secs > 0) {
            if (secs < 90) wait = QString::number(secs) + " seconds";
            else if (secs < 5400)
                wait = QString::number((secs + 30) / 60) + " minutes";
            else
                wait = QString::number((secs + 1800) / 3600) + " hours";
        }
        return QStringLiteral("Open-Meteo rate limit reached — the free "
                              "quota for this network is used up for now")
            + (wait.isEmpty() ? QStringLiteral(". Try again later")
                              : QStringLiteral("; try again in about ")
                                    + wait);
    }
    if (status >= 400)
        return QStringLiteral(
            "the weather service couldn't answer just now");
    return QStringLiteral("you may be offline");
}
QNetworkRequest requestFor(const QUrl& url) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("GlassOS-Weather/0.1 (Open-Meteo client)"));
    req.setTransferTimeout(15000);
    return req;
}

int severityRank(const QString& severity) {
    if (severity == QStringLiteral("extreme")) return 4;
    if (severity == QStringLiteral("severe")) return 3;
    if (severity == QStringLiteral("warning")) return 2;
    if (severity == QStringLiteral("watch")) return 1;
    return 0; // advisory / unknown
}
QVariantMap makeAlert(const QString& id, const QString& severity,
                      const QString& title, const QString& detail,
                      const QString& when, const QString& source,
                      bool official) {
    return QVariantMap{{QStringLiteral("id"), id},
                       {QStringLiteral("severity"), severity},
                       {QStringLiteral("title"), title},
                       {QStringLiteral("detail"), detail},
                       {QStringLiteral("when"), when},
                       {QStringLiteral("source"), source},
                       {QStringLiteral("official"), official}};
}
void sortAlerts(QVariantList& alerts) {
    std::stable_sort(alerts.begin(), alerts.end(),
                     [](const QVariant& a, const QVariant& b) {
        QVariantMap ma = a.toMap(), mb = b.toMap();
        int ra = severityRank(ma.value(QStringLiteral("severity")).toString());
        int rb = severityRank(mb.value(QStringLiteral("severity")).toString());
        if (ra != rb) return ra > rb;
        return ma.value(QStringLiteral("official")).toBool()
            && !mb.value(QStringLiteral("official")).toBool();
    });
}
// Rough US bounding box (CONUS + Alaska + Hawaii + Puerto Rico);
// api.weather.gov itself rejects points outside its coverage, and
// that reply is handled honestly, so a generous box is safe.
bool isUsCoords(double lat, double lon) {
    bool conus = lat >= 24.0 && lat <= 50.0 && lon >= -125.0 && lon <= -66.0;
    bool alaska = lat >= 51.0 && lat <= 72.0 && lon >= -180.0 && lon <= -129.0;
    bool hawaii = lat >= 18.0 && lat <= 23.0 && lon >= -162.0 && lon <= -154.0;
    bool puertoRico = lat >= 17.5 && lat <= 18.6 && lon >= -68.0 && lon <= -65.0;
    return conus || alaska || hawaii || puertoRico;
}
QString displayIso(const QString& iso) {
    QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt.isValid() ? dt.toString(QStringLiteral("MMM d, HH:mm")) : iso;
}

// Severe-weather alerts derived from the Open-Meteo forecast already
// fetched for this place. These are threshold checks on a forecast,
// NOT official warnings, and every alert says so via its source.
// Window: current conditions + next 24 h + today/tomorrow daily.
QVariantList derivedAlerts(const QVariantMap& p, const QJsonObject& hourly,
                            const QJsonObject& daily, int start,
                            weatherunits::WindUnit windUnit,
                            weatherunits::PrecipUnit precipUnit,
                            weatherunits::DistanceUnit distanceUnit,
                            bool fahrenheit) {
    const QString source = QStringLiteral(
        "Open-Meteo forecast · derived from thresholds, not an official warning");
    const QString day = p.value(QStringLiteral("updated")).toString().left(10);
    const QString coord = QString::number(
                              p.value(QStringLiteral("lat")).toDouble(), 'f', 2)
        + QLatin1Char(',') + QString::number(
                              p.value(QStringLiteral("lon")).toDouble(), 'f', 2);
    auto idFor = [&](const char* type) {
        return QStringLiteral("derived:") + QString::fromLatin1(type)
            + QLatin1Char(':') + coord + QLatin1Char(':') + day;
    };
    QJsonArray hTime = hourly.value(QStringLiteral("time")).toArray();
    QJsonArray hCode = hourly.value(QStringLiteral("weather_code")).toArray();
    QJsonArray hApparent = hourly.value(QStringLiteral("apparent_temperature")).toArray();
    QJsonArray hPrecip = hourly.value(QStringLiteral("precipitation")).toArray();
    QJsonArray hGust = hourly.value(QStringLiteral("wind_gusts_10m")).toArray();
    QJsonArray hTemp = hourly.value(QStringLiteral("temperature_2m")).toArray();
    QJsonArray hProb = hourly.value(QStringLiteral("precipitation_probability")).toArray();
    QJsonArray hVis = hourly.value(QStringLiteral("visibility")).toArray();
    const int end = qMin(start + 24, int(hTime.size()));
    int thunderAt = -1, hailAt = -1;
    double maxGust = p.value(QStringLiteral("gusts")).toDouble();
    QString maxGustWhen = QStringLiteral("Now");
    double maxPrecip = 0; QString maxPrecipWhen;
    double maxFeels = p.value(QStringLiteral("feels")).toDouble();
    double minFeels = maxFeels;
    for (int i = start; i < end; ++i) {
        int code = int(at(hCode, i));
        if ((code == 96 || code == 99) && hailAt < 0) hailAt = i;
        if (code >= 95 && thunderAt < 0) thunderAt = i;
        if (at(hGust, i) > maxGust) {
            maxGust = at(hGust, i);
            maxGustWhen = timeOf(hTime.at(i).toString());
        }
        if (at(hPrecip, i) > maxPrecip) {
            maxPrecip = at(hPrecip, i);
            maxPrecipWhen = timeOf(hTime.at(i).toString());
        }
        maxFeels = qMax(maxFeels, at(hApparent, i, maxFeels));
        minFeels = qMin(minFeels, at(hApparent, i, minFeels));
    }
    QJsonArray dPrecip = daily.value(QStringLiteral("precipitation_sum")).toArray();
    QJsonArray dSnow = daily.value(QStringLiteral("snowfall_sum")).toArray();
    QJsonArray dGust = daily.value(QStringLiteral("wind_gusts_10m_max")).toArray();
    double dayPrecip = 0, daySnow = 0;
    for (int d = 0; d < qMin(2, int(dPrecip.size())); ++d) {
        dayPrecip = qMax(dayPrecip, at(dPrecip, d));
        daySnow = qMax(daySnow, at(dSnow, d));
        maxGust = qMax(maxGust, at(dGust, d));
    }
    QVariantList alerts;
    int curCode = p.value(QStringLiteral("code")).toInt();
    if (hailAt >= 0 || curCode == 96 || curCode == 99) {
        alerts << makeAlert(
            idFor("hail"), QStringLiteral("severe"),
            QStringLiteral("Thunderstorm with hail"),
            QStringLiteral("Open-Meteo forecasts a thunderstorm with hail "
                           "for this place. Stay indoors and away from "
                           "windows while it passes."),
            curCode >= 96 ? QStringLiteral("Now")
                          : timeOf(hTime.at(hailAt).toString()),
            source, false);
    } else if (thunderAt >= 0 || curCode == 95) {
        alerts << makeAlert(
            idFor("thunderstorm"), QStringLiteral("warning"),
            QStringLiteral("Thunderstorm expected"),
            QStringLiteral("Open-Meteo forecasts thunderstorms for this "
                           "place within the next 24 hours."),
            curCode == 95 ? QStringLiteral("Now")
                          : timeOf(hTime.at(thunderAt).toString()),
            source, false);
    }
    if (maxGust >= 60.0) {
        alerts << makeAlert(
            idFor("wind"),
            maxGust >= 90.0 ? QStringLiteral("extreme")
                : maxGust >= 75.0 ? QStringLiteral("severe")
                                  : QStringLiteral("warning"),
            QStringLiteral("Damaging wind gusts"),
            QStringLiteral("Forecast gusts reach %1. Secure loose "
                           "outdoor items and take care travelling.")
                .arg(weatherunits::formatWind(maxGust, windUnit)),
            maxGustWhen, source, false);
    }
    if (maxPrecip >= 15.0 || dayPrecip >= 50.0) {
        alerts << makeAlert(
            idFor("rain"),
            (maxPrecip >= 25.0 || dayPrecip >= 75.0)
                ? QStringLiteral("severe") : QStringLiteral("warning"),
            QStringLiteral("Heavy rain"),
            QStringLiteral("Forecast rainfall peaks at %1 in an hour "
                           "and %2 in a day. Watch for local flooding "
                           "and waterlogged roads.")
                .arg(weatherunits::formatPrecip(maxPrecip, precipUnit),
                     weatherunits::formatPrecip(dayPrecip, precipUnit)),
            maxPrecipWhen, source, false);
    }
    if (daySnow >= 15.0) {
        alerts << makeAlert(
            idFor("snow"),
            daySnow >= 25.0 ? QStringLiteral("severe")
                            : QStringLiteral("warning"),
            QStringLiteral("Heavy snow"),
            QStringLiteral("Forecast snowfall reaches %1 in a day. "
                           "Expect disrupted travel.")
                .arg(weatherunits::formatSnow(daySnow, precipUnit)),
            QStringLiteral("Today / tomorrow"), source, false);
    }
    if (maxFeels >= 40.0) {
        alerts << makeAlert(
            idFor("heat"),
            maxFeels >= 43.0 ? QStringLiteral("severe")
                             : QStringLiteral("warning"),
            QStringLiteral("Extreme heat"),
            QStringLiteral("It will feel like up to %1 in the next "
                           "24 hours. Stay hydrated and avoid midday sun.")
                .arg(alertTemp(maxFeels, fahrenheit)),
            QStringLiteral("Next 24 hours"), source, false);
    }
    if (minFeels <= -18.0) {
        alerts << makeAlert(
            idFor("cold"),
            minFeels <= -25.0 ? QStringLiteral("severe")
                              : QStringLiteral("warning"),
            QStringLiteral("Extreme cold"),
            QStringLiteral("It will feel like down to %1 in the next "
                           "24 hours. Dress for frostbite risk outdoors.")
                .arg(alertTemp(minFeels, fahrenheit)),
            QStringLiteral("Next 24 hours"), source, false);
    }
    double visKm = p.value(QStringLiteral("visibility")).toDouble();
    if (visKm >= 0.0 && visKm < 0.2) {
        alerts << makeAlert(
            idFor("fog"), QStringLiteral("warning"),
            QStringLiteral("Dense fog"),
            QStringLiteral("Visibility is about %1 right now. Drive "
                           "slowly and use fog lights.")
                .arg(weatherunits::formatElevation(
                    visKm * 1000.0, distanceUnit)),
            QStringLiteral("Now"), source, false);
    }
    double uv = p.value(QStringLiteral("uvMax")).toDouble();
    if (uv >= 11.0) {
        alerts << makeAlert(
            idFor("uv"), QStringLiteral("warning"),
            QStringLiteral("Extreme UV"),
            QStringLiteral("Today's UV index peaks at %1. Seek shade and "
                           "use sunscreen.")
                .arg(uv, 0, 'f', 1),
            QStringLiteral("Today"), source, false);
    }
    // Frost / fog / rain-soon advisories from the same forecast
    // (derived, not official — the source line says so). These are
    // advisory severity, so they never trigger a notification.
    double minTemp = 1e9; QString minTempWhen;
    double minVisKm = -1; QString minVisWhen;
    int rainSoonAt = -1;
    for (int i = start; i < end; ++i) {
        if (!hTemp.at(i).isNull() && at(hTemp, i) < minTemp) {
            minTemp = at(hTemp, i);
            minTempWhen = timeOf(hTime.at(i).toString());
        }
        if (i < hVis.size() && !hVis.at(i).isNull()) {
            double km = hVis.at(i).toDouble() / 1000.0;
            if (minVisKm < 0 || km < minVisKm) {
                minVisKm = km;
                minVisWhen = timeOf(hTime.at(i).toString());
            }
        }
        if (rainSoonAt < 0 && i - start <= 3 && i > start
            && at(hProb, i) >= 70.0)
            rainSoonAt = i;
    }
    if (minTemp <= 0.0) {
        alerts << makeAlert(
            idFor("frost"),
            minTemp <= -3.0 ? QStringLiteral("warning")
                            : QStringLiteral("advisory"),
            QStringLiteral("Frost expected"),
            QStringLiteral("Forecast temperature falls to %1. "
                           "Protect tender plants and expect icy "
                           "patches on untreated surfaces.")
                .arg(alertTemp(minTemp, fahrenheit)),
            minTempWhen, source, false);
    }
    if (minVisKm >= 0.0 && minVisKm < 0.5
        && !(visKm >= 0.0 && visKm < 0.2)) {
        alerts << makeAlert(
            idFor("fog-forecast"), QStringLiteral("advisory"),
            QStringLiteral("Fog expected"),
            QStringLiteral("Forecast visibility drops to about %1. "
                           "Allow extra time travelling.")
                .arg(weatherunits::formatElevation(
                    minVisKm * 1000.0, distanceUnit)),
            minVisWhen, source, false);
    }
    if (rainSoonAt >= 0
        && p.value(QStringLiteral("precip")).toDouble() <= 0.0) {
        alerts << makeAlert(
            idFor("rain-soon"), QStringLiteral("advisory"),
            QStringLiteral("Rain likely soon"),
            QStringLiteral("Precipitation chance reaches %1% within "
                           "the next few hours.")
                .arg(int(at(hProb, rainSoonAt))),
            timeOf(hTime.at(rainSoonAt).toString()), source, false);
    }
    // Humidex / instability advisories (derived, advisory only).
    if (p.contains(QStringLiteral("humidex"))
        && p.value(QStringLiteral("humidex")).toDouble() >= 40.0) {
        alerts << makeAlert(
            idFor("humidex"), QStringLiteral("advisory"),
            QStringLiteral("Oppressive humidity (humidex)"),
            QStringLiteral("The humidex is %1 — %2. Take breaks "
                           "and drink water when working outdoors.")
                .arg(qRound(p.value(QStringLiteral("humidex"))
                                .toDouble()))
                .arg(p.value(QStringLiteral("humidexCategory"))
                         .toString().toLower()),
            QStringLiteral("Now"), source, false);
    }
    if (p.contains(QStringLiteral("capePeak"))
        && p.value(QStringLiteral("capePeak")).toDouble() >= 2500.0
        && thunderAt >= 0) {
        alerts << makeAlert(
            idFor("instability"), QStringLiteral("advisory"),
            QStringLiteral("Strong thunderstorm energy (CAPE)"),
            QStringLiteral("Forecast CAPE peaks at %1 J/kg around "
                           "%2, with thunderstorms in the forecast "
                           "— storms that form could be intense.")
                .arg(qRound(p.value(QStringLiteral("capePeak"))
                                .toDouble()))
                .arg(p.value(QStringLiteral("capePeakLabel"))
                         .toString()),
            p.value(QStringLiteral("capePeakLabel")).toString(),
            source, false);
    }
    sortAlerts(alerts);
    return alerts;
}

// Security batch1175: places.json holds saved places and the
// precise current-location fix. load() was a bare QFile
// ReadOnly + readAll() in the constructor, so a planted FIFO
// (or symlink to one / to a device) hung Weather on open
// forever and an oversize store streamed whole into memory
// (100 capped places with capped snapshots fit far under
// 8 MiB). Judge the opened fd itself (symlink-swap-proof):
// regular file only, bounded read; anything else reads as
// no places. Mirrors Podcasts readBoundedStore (batch381).
constexpr qint64 kMaxPlacesStoreBytes = 8 * 1024 * 1024;
bool readBoundedPlacesStore(const QString& path, QByteArray* out) {
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode)
              && st.st_size <= kMaxPlacesStoreBytes;
    QByteArray data;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxPlacesStoreBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (ok) *out = data;
    return ok;
}
} // namespace

WeatherBackend::WeatherBackend(QObject* parent) : QObject(parent) {
    m_locationTimer.setSingleShot(true);
    // 9 s, not 30: a system with no location source (VM, no Wi-Fi
    // scan) never answers, and half a minute of spinner followed
    // by a technical error read as a broken app. On timeout the
    // approximate internet-connection lookup takes over.
    m_locationTimer.setInterval(9000);
    connect(&m_locationTimer, &QTimer::timeout, this, [this] {
        geoClueFailed(weatherlocation::Failure::Timeout,
                      m_locationGeneration);
    });
    load();
    // Tile-cache prune walks/stats every cached PNG; idle
    // work, never pre-paint (perf Dec 23).
    QTimer::singleShot(5000, this,
                       &WeatherBackend::pruneMapCache);
    refreshAll(); // real forecasts for saved places; no-op if none
}

QString WeatherBackend::storePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/places.json");
}

void WeatherBackend::load() {
    QByteArray raw;
    // First run (missing), non-regular or oversize store: no
    // places, and the app still opens (batch1175).
    if (!readBoundedPlacesStore(storePath(), &raw)) return;
    QJsonDocument doc = QJsonDocument::fromJson(raw);
    QJsonArray arr;
    if (doc.isArray()) {
        arr = doc.array(); // v1 format: bare array of places
    } else {
        QJsonObject root = doc.object();
        arr = root.value(QStringLiteral("places")).toArray();
        m_fahrenheit = root.value(QStringLiteral("fahrenheit")).toBool();
        // Units: a store from before they existed (or a corrupt
        // value) starts from the old °F-chained behaviour; a stored
        // choice is then independent of the temperature toggle.
        m_windUnit = weatherunits::parseWindUnit(
                         root.value(QStringLiteral("windUnit")).toString())
                         .value_or(weatherunits::defaultWindUnit(
                             m_fahrenheit));
        m_pressureUnit = weatherunits::parsePressureUnit(
                             root.value(QStringLiteral("pressureUnit"))
                                 .toString())
                             .value_or(weatherunits::PressureUnit::Hpa);
        // Precip/distance were metric-only before, so a store
        // without them (or corrupt) starts metric for everyone —
        // no °F chaining to migrate from.
        m_precipUnit = weatherunits::parsePrecipUnit(
                           root.value(QStringLiteral("precipUnit"))
                               .toString())
                           .value_or(weatherunits::PrecipUnit::Mm);
        m_distanceUnit = weatherunits::parseDistanceUnit(
                             root.value(QStringLiteral("distanceUnit"))
                                 .toString())
                             .value_or(weatherunits::DistanceUnit::Km);
        m_selected = root.value(QStringLiteral("selected")).toInt();
        m_mapZoom = weathermap::clampZoom(
            root.value(QStringLiteral("mapZoom"))
                .toInt(weathermap::kDefaultZoom));
        // Drifted ids/timestamps must not suppress alerts forever
        // (batch348): strict numeric, inside the prune window.
        m_notifiedAlerts = weatherplaces::normalizeNotifiedAlerts(
            root.value(QStringLiteral("notifiedAlerts")).toObject(),
            QDateTime::currentSecsSinceEpoch());
    }
    // Never hand raw stored JSON to QML/fetch (batch348): only
    // places the app itself could have written survive, selection
    // following its place past dropped rows.
    m_places = weatherplaces::normalizeStoredPlaces(arr, m_selected);
    // A hand-edited store may interleave pinned/unpinned places;
    // pinned-first is the sidebar invariant (selection follows).
    weatherplaces::applyPinOrder(m_places, m_selected);
    if (m_selected < 0 || m_selected >= m_places.size()) m_selected = 0;
}

void WeatherBackend::save() const {
    QJsonArray arr;
    for (const QVariant& v : m_places)
        arr << QJsonObject::fromVariantMap(v.toMap());
    QJsonObject notified;
    for (auto it = m_notifiedAlerts.begin(); it != m_notifiedAlerts.end(); ++it)
        notified[it.key()] = double(it.value());
    QJsonObject root{
        {QStringLiteral("fahrenheit"), m_fahrenheit},
        {QStringLiteral("windUnit"), windUnit()},
        {QStringLiteral("pressureUnit"), pressureUnit()},
        {QStringLiteral("precipUnit"), precipUnit()},
        {QStringLiteral("distanceUnit"), distanceUnit()},
        {QStringLiteral("selected"), m_selected},
        {QStringLiteral("mapZoom"), m_mapZoom},
        {QStringLiteral("notifiedAlerts"), notified},
        {QStringLiteral("places"), arr}};
    // Security batch1175: a bare QSaveFile landed the store
    // default-umask 0644 (saved places + precise current
    // location readable by other local accounts wherever home
    // is traversable; the other private stores save 0600), a
    // pre-existing loose store stayed loose, and commit wrote
    // through a planted symlink at the store path, overwriting
    // its target outside AppData. Drop the link first so the
    // save lands as a regular file here (the rename also
    // replaces a FIFO entry instead of blocking on it), write
    // checked (write + flush, so a short write never commits
    // a truncated temp over the previous store), and set 0600
    // on the open temp so the renamed store is owner-only
    // from birth.
    const QString path = storePath();
    if (!GlassPrivateStore::prepareSave(path)) return;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    const QByteArray bytes =
        QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return;
    }
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
}

void WeatherBackend::setFahrenheit(bool v) {
    if (m_fahrenheit == v) return;
    m_fahrenheit = v;
    save();
    emit changed();
}

void WeatherBackend::setWindUnit(const QString& v) {
    auto unit = weatherunits::parseWindUnit(v);
    if (!unit || *unit == m_windUnit) return; // never guess a unit
    m_windUnit = *unit;
    save();
    emit changed();
}

void WeatherBackend::setPressureUnit(const QString& v) {
    auto unit = weatherunits::parsePressureUnit(v);
    if (!unit || *unit == m_pressureUnit) return;
    m_pressureUnit = *unit;
    save();
    emit changed();
}

void WeatherBackend::setPrecipUnit(const QString& v) {
    auto unit = weatherunits::parsePrecipUnit(v);
    if (!unit || *unit == m_precipUnit) return; // never guess a unit
    m_precipUnit = *unit;
    save();
    emit changed();
}

void WeatherBackend::setDistanceUnit(const QString& v) {
    auto unit = weatherunits::parseDistanceUnit(v);
    if (!unit || *unit == m_distanceUnit) return;
    m_distanceUnit = *unit;
    save();
    emit changed();
}

void WeatherBackend::setSelectedIndex(int v) {
    if (v < 0 || v >= m_places.size() || m_selected == v) return;
    m_selected = v;
    save();
    emit changed();
}

void WeatherBackend::beginRequest() { ++m_pending; emit changed(); }
void WeatherBackend::endRequest() { --m_pending; emit changed(); }

void WeatherBackend::clearSearch() {
    ++m_searchSeq; // invalidate any in-flight search reply
    m_searchResults.clear();
    m_searchNote.clear();
    m_searching = false;
    emit changed();
}

void WeatherBackend::searchPlaces(const QString& queryRaw) {
    QString query = queryRaw.trimmed();
    if (query.size() < 2) { clearSearch(); return; }
    if (m_searching && query == m_searchQuery) return; // already asking
    m_searchQuery = query;
    const int seq = ++m_searchSeq;
    m_searching = true;
    m_searchNote.clear();
    emit changed();
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), query);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("6"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("en"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);
    QNetworkReply* reply = m_net.get(requestFor(url));
    weatherbody::guardReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, query, seq] {
        reply->deleteLater();
        if (seq != m_searchSeq) return; // a newer keystroke superseded us
        m_searching = false;
        if (reply->error() != QNetworkReply::NoError) {
            m_searchResults.clear();
            m_searchNote = QStringLiteral("Place search unavailable: ")
                + failureText(reply) + QLatin1Char('.');
            emit changed();
            return;
        }
        QJsonArray results = QJsonDocument::fromJson(reply->readAll())
                                 .object().value(QStringLiteral("results")).toArray();
        m_searchResults.clear();
        for (const QJsonValue& v : results) {
            QJsonObject r = v.toObject();
            QString region = r.value(QStringLiteral("admin1")).toString();
            QString country = r.value(QStringLiteral("country")).toString();
            if (!country.isEmpty())
                region = region.isEmpty() ? country
                                          : region + QStringLiteral(", ") + country;
            m_searchResults << QVariantMap{
                {QStringLiteral("name"), r.value(QStringLiteral("name")).toString()},
                {QStringLiteral("region"), region},
                {QStringLiteral("lat"), r.value(QStringLiteral("latitude")).toDouble()},
                {QStringLiteral("lon"), r.value(QStringLiteral("longitude")).toDouble()},
                {QStringLiteral("tz"), r.value(QStringLiteral("timezone")).toString()}};
        }
        m_searchNote = m_searchResults.isEmpty()
            ? QStringLiteral("No place found for \"") + query
                  + QStringLiteral("\". Try a city name.")
            : QString();
        emit changed();
    });
}

int WeatherBackend::addResolved(const QString& name, const QString& region,
                                double lat, double lon) {
    for (int i = 0; i < m_places.size(); ++i) {
        QVariantMap p = m_places.at(i).toMap();
        if (qAbs(p.value(QStringLiteral("lat")).toDouble() - lat) < 0.01
            && qAbs(p.value(QStringLiteral("lon")).toDouble() - lon) < 0.01) {
            m_selected = i;
            save();
            emit changed();
            return i;
        }
    }
    if (m_places.size() >= weatherplaces::kMaxStoredPlaces) {
        m_error = QStringLiteral(
            "You already have 100 saved places — remove one before "
            "adding another.");
        emit changed();
        return -1;
    }
    m_places << QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("region"), region},
        {QStringLiteral("lat"), lat},
        {QStringLiteral("lon"), lon},
        {QStringLiteral("hasData"), false},
        {QStringLiteral("stale"), false}};
    m_selected = int(m_places.size()) - 1;
    m_error.clear();
    save();
    emit changed();
    fetchForecast(m_selected);
    return m_selected;
}

int WeatherBackend::addSearchResult(int index) {
    if (index < 0 || index >= m_searchResults.size()) return -1;
    QVariantMap r = m_searchResults.at(index).toMap();
    int placeIndex = addResolved(r.value(QStringLiteral("name")).toString(),
                                 r.value(QStringLiteral("region")).toString(),
                                 r.value(QStringLiteral("lat")).toDouble(),
                                 r.value(QStringLiteral("lon")).toDouble());
    clearSearch();
    return placeIndex;
}

void WeatherBackend::addPlace(const QString& name) {
    QString query = name.trimmed();
    if (query.isEmpty()) return;
    m_error.clear();
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), query);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("en"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);
    beginRequest();
    QNetworkReply* reply = m_net.get(requestFor(url));
    weatherbody::guardReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, query] {
        reply->deleteLater();
        endRequest();
        if (reply->error() != QNetworkReply::NoError) {
            m_error = QStringLiteral("Could not look up \"") + query
                + QStringLiteral("\": ") + failureText(reply)
                + QStringLiteral(". Nothing was added.");
            emit changed();
            return;
        }
        QJsonArray results = QJsonDocument::fromJson(reply->readAll())
                                 .object().value(QStringLiteral("results")).toArray();
        if (results.isEmpty()) {
            m_error = QStringLiteral("Open-Meteo found no place called \"") + query
                + QStringLiteral("\". Try a city name, e.g. \"Pune\".");
            emit changed();
            return;
        }
        QJsonObject r = results.first().toObject();
        QString region = r.value(QStringLiteral("admin1")).toString();
        QString country = r.value(QStringLiteral("country")).toString();
        if (!country.isEmpty())
            region = region.isEmpty() ? country : region + QStringLiteral(", ") + country;
        addResolved(r.value(QStringLiteral("name")).toString(), region,
                    r.value(QStringLiteral("latitude")).toDouble(),
                    r.value(QStringLiteral("longitude")).toDouble());
    });
}

void WeatherBackend::removePlace(int index) {
    if (index < 0 || index >= m_places.size()) return;
    m_places.removeAt(index);
    if (index < m_selected) --m_selected;
    if (m_selected >= m_places.size())
        m_selected = qMax(0, int(m_places.size()) - 1);
    save();
    emit changed();
}

bool WeatherBackend::movePlace(int from, int to) {
    if (!weatherplaces::movePlace(m_places, m_selected, from, to))
        return false;
    save(); // sidebar order + adjusted selection persist together
    emit changed();
    return true;
}

bool WeatherBackend::movePlaceBy(int index, int delta) {
    // Bounds-check (overflow-safe) before index + delta is formed.
    if (!weatherplaces::canMove(int(m_places.size()), index, delta))
        return false;
    return movePlace(index, index + delta);
}
bool WeatherBackend::renamePlace(int index, const QString& nickname) {
    if (!weatherplaces::renamePlace(m_places, index, nickname))
        return false;
    save();
    emit changed();
    return true;
}

bool WeatherBackend::togglePin(int index) {
    if (index < 0 || index >= m_places.size()) return false;
    bool pinned = weatherplaces::isPinned(m_places.at(index).toMap());
    if (!weatherplaces::setPinned(m_places, m_selected, index,
                                  !pinned))
        return false;
    save(); // pin flag + new order + selection persist together
    emit changed();
    return true;
}

QString WeatherBackend::summaryText(int index) const {
    if (index < 0 || index >= m_places.size()) return QString();
    return weathersummary::summaryText(
        m_places.at(index).toMap(), m_fahrenheit, m_windUnit,
        m_pressureUnit, m_precipUnit, m_distanceUnit,
        QDateTime::currentSecsSinceEpoch());
}

bool WeatherBackend::copyText(const QString& text) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (text.isEmpty() || !clip) return false;
    clip->setText(text);
    return true;
}
bool WeatherBackend::copySummary(int index) {
    return copyText(summaryText(index));
}
QString WeatherBackend::summaryMarkdown(int index) const {
    if (index < 0 || index >= m_places.size()) return QString();
    return weathersummary::summaryMarkdown(
        m_places.at(index).toMap(), m_fahrenheit, m_windUnit,
        m_pressureUnit, m_precipUnit, m_distanceUnit,
        QDateTime::currentSecsSinceEpoch());
}
bool WeatherBackend::copySummaryMarkdown(int index) {
    return copyText(summaryMarkdown(index));
}
bool WeatherBackend::setPlaceNote(int index, const QString& note) {
    if (index < 0 || index >= m_places.size()) return false;
    QVariantMap p = m_places.at(index).toMap();
    QString trimmed = note.trimmed().left(200);
    if (trimmed.isEmpty()) p.remove(QStringLiteral("note"));
    else p[QStringLiteral("note")] = trimmed;
    m_places[index] = p;
    save();
    emit changed();
    return true;
}
QString WeatherBackend::hourlyCsv(int index) const {
    if (index < 0 || index >= m_places.size()) return QString();
    return weathersummary::hourlyCsv(m_places.at(index).toMap(),
                                     m_fahrenheit);
}
bool WeatherBackend::copyHourlyCsv(int index) {
    return copyText(hourlyCsv(index));
}
QString WeatherBackend::hourlyMarkdownTable(int index) const {
    if (index < 0 || index >= m_places.size()) return QString();
    return weathersummary::hourlyMarkdownTable(
        m_places.at(index).toMap(), m_fahrenheit);
}
bool WeatherBackend::copyHourlyMarkdownTable(int index) {
    return copyText(hourlyMarkdownTable(index));
}

void WeatherBackend::refreshAll() {
    for (int i = 0; i < m_places.size(); ++i) fetchForecast(i);
    emit changed();
}

void WeatherBackend::refreshPlace(int index) { fetchForecast(index); }

void WeatherBackend::fetchForecast(int index) {
    if (index < 0 || index >= m_places.size()) return;
    QVariantMap place = m_places.at(index).toMap();
    QPair<double, double> key{
        place.value(QStringLiteral("lat")).toDouble(),
        place.value(QStringLiteral("lon")).toDouble()};
    if (!m_fetchQueue.contains(key)) m_fetchQueue << key;
    emit changed();
    processFetchQueue();
}
void WeatherBackend::processFetchQueue() {
    if (m_fetchActive) return;
    while (!m_fetchQueue.isEmpty()) {
        QPair<double, double> key = m_fetchQueue.takeFirst();
        for (int i = 0; i < m_places.size(); ++i) {
            QVariantMap p = m_places.at(i).toMap();
            if (p.value(QStringLiteral("lat")).toDouble() == key.first
                && p.value(QStringLiteral("lon")).toDouble() == key.second) {
                m_fetchActive = true;
                fetchForecastNow(i);
                return;
            }
        }
    }
    emit changed();
}
void WeatherBackend::finishFetch() {
    m_fetchActive = false;
    emit changed();
    processFetchQueue();
}

void WeatherBackend::fetchForecastNow(int index) {
    if (index < 0 || index >= m_places.size()) return;
    QVariantMap place = m_places.at(index).toMap();
    double lat = place.value(QStringLiteral("lat")).toDouble();
    double lon = place.value(QStringLiteral("lon")).toDouble();
    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(lat, 'f', 4));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(lon, 'f', 4));
    q.addQueryItem(QStringLiteral("current"),
                   QStringLiteral("temperature_2m,relative_humidity_2m,"
                                  "apparent_temperature,is_day,precipitation,"
                                  "weather_code,cloud_cover,pressure_msl,"
                                  "wind_speed_10m,wind_direction_10m,"
                                  "wind_gusts_10m,rain,showers,snowfall,"
                                  "surface_pressure"));
    q.addQueryItem(QStringLiteral("hourly"),
                   QStringLiteral("temperature_2m,weather_code,is_day,"
                                  "precipitation_probability,dew_point_2m,"
                                  "visibility,apparent_temperature,"
                                  "precipitation,wind_gusts_10m,"
                                  "pressure_msl,relative_humidity_2m,"
                                  "uv_index,wind_speed_10m,"
                                  "wind_direction_10m,cloud_cover,rain,"
                                  "showers,snowfall,cloud_cover_low,"
                                  "cloud_cover_mid,cloud_cover_high,"
                                  "freezing_level_height,cape,"
                                  "shortwave_radiation,snow_depth"));
    q.addQueryItem(QStringLiteral("daily"),
                   QStringLiteral("weather_code,temperature_2m_max,"
                                  "temperature_2m_min,sunrise,sunset,"
                                  "uv_index_max,precipitation_sum,"
                                  "precipitation_probability_max,"
                                  "wind_speed_10m_max,wind_gusts_10m_max,"
                                  "snowfall_sum,apparent_temperature_max,"
                                  "apparent_temperature_min,"
                                  "daylight_duration,sunshine_duration,"
                                  "rain_sum,showers_sum,"
                                  "precipitation_hours,"
                                  "wind_direction_10m_dominant,"
                                  "et0_fao_evapotranspiration,"
                                  "temperature_2m_mean"));
    q.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("10"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    url.setQuery(q);
    beginRequest();
    QNetworkReply* reply = m_net.get(requestFor(url));
    weatherbody::guardReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, lat, lon] {
        reply->deleteLater();
        endRequest();
        // Find the place again by coordinates: the list may have changed.
        int idx = -1;
        for (int i = 0; i < m_places.size(); ++i) {
            QVariantMap p = m_places.at(i).toMap();
            if (p.value(QStringLiteral("lat")).toDouble() == lat
                && p.value(QStringLiteral("lon")).toDouble() == lon) { idx = i; break; }
        }
        if (idx < 0) { finishFetch(); return; }
        QVariantMap p = m_places.at(idx).toMap();
        if (reply->error() != QNetworkReply::NoError) {
            // Keep any last-known snapshot, marked stale; say so plainly.
            if (p.value(QStringLiteral("hasData")).toBool())
                p[QStringLiteral("stale")] = true;
            m_places[idx] = p;
            m_error = QStringLiteral("Could not refresh weather: ")
                + failureText(reply)
                + (p.value(QStringLiteral("hasData")).toBool()
                       ? QStringLiteral(". Showing the last fetched "
                                        "forecast, marked stale.")
                       : QStringLiteral(". No weather is shown until a "
                                        "fetch succeeds."));
            save();
            emit changed();
            finishFetch();
            return;
        }
        QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        QJsonObject cur = root.value(QStringLiteral("current")).toObject();
        if (cur.isEmpty()) {
            m_error = QStringLiteral("Open-Meteo returned no current weather "
                                     "for this place.");
            emit changed();
            finishFetch();
            return;
        }
        QJsonObject hourly = root.value(QStringLiteral("hourly")).toObject();
        QJsonObject daily = root.value(QStringLiteral("daily")).toObject();
        QString nowIso = cur.value(QStringLiteral("time")).toString();
        int code = int(cur.value(QStringLiteral("weather_code")).toDouble());

        p[QStringLiteral("hasData")] = true;
        p[QStringLiteral("stale")] = false;
        p[QStringLiteral("temp")] = cur.value(QStringLiteral("temperature_2m")).toDouble();
        p[QStringLiteral("feels")] = cur.value(QStringLiteral("apparent_temperature")).toDouble();
        p[QStringLiteral("humidity")] = int(cur.value(QStringLiteral("relative_humidity_2m")).toDouble());
        p[QStringLiteral("cloudCover")] = int(cur.value(QStringLiteral("cloud_cover")).toDouble());
        p[QStringLiteral("pressure")] = cur.value(QStringLiteral("pressure_msl")).toDouble();
        p[QStringLiteral("precip")] = cur.value(QStringLiteral("precipitation")).toDouble();
        // Current rain/showers/snowfall + surface pressure, only
        // when the API reported them (never zero-filled).
        for (const char* key : {"rain", "showers", "snowfall",
                                "surface_pressure"}) {
            QJsonValue v = cur.value(QString::fromLatin1(key));
            QString storeKey = key == QStringLiteral("surface_pressure")
                ? QStringLiteral("surfacePressure")
                : QString::fromLatin1(key);
            if (!v.isNull() && v.isDouble()) p[storeKey] = v.toDouble();
            else p.remove(storeKey);
        }
        p[QStringLiteral("wind")] = cur.value(QStringLiteral("wind_speed_10m")).toDouble();
        p[QStringLiteral("gusts")] = cur.value(QStringLiteral("wind_gusts_10m")).toDouble();
        double dir = cur.value(QStringLiteral("wind_direction_10m")).toDouble();
        p[QStringLiteral("windDir")] = dir;
        p[QStringLiteral("windCompass")] = compassFor(dir);
        p[QStringLiteral("code")] = code;
        p[QStringLiteral("kind")] = kindFor(code);
        p[QStringLiteral("condition")] = conditionFor(code);
        p[QStringLiteral("isDay")] = cur.value(QStringLiteral("is_day")).toDouble() > 0.5;
        p[QStringLiteral("timezone")] = root.value(QStringLiteral("timezone")).toString();
        // Place-local clock for the sidebar cards (reference layout).
        p[QStringLiteral("utcOffset")] =
            int(root.value(QStringLiteral("utc_offset_seconds")).toDouble());
        p[QStringLiteral("elevation")] = root.value(QStringLiteral("elevation")).toDouble();
        // Copy first: QString::replace mutates in place, and nowIso is
        // still needed below to locate the current hour.
        p[QStringLiteral("updated")] =
            QString(nowIso).replace(QLatin1Char('T'), QLatin1Char(' '));

        // Hourly: the next 24 hours starting at the current hour.
        QJsonArray hTime = hourly.value(QStringLiteral("time")).toArray();
        QJsonArray hTemp = hourly.value(QStringLiteral("temperature_2m")).toArray();
        QJsonArray hCode = hourly.value(QStringLiteral("weather_code")).toArray();
        QJsonArray hDay = hourly.value(QStringLiteral("is_day")).toArray();
        QJsonArray hProb = hourly.value(QStringLiteral("precipitation_probability")).toArray();
        QJsonArray hDew = hourly.value(QStringLiteral("dew_point_2m")).toArray();
        QJsonArray hVis = hourly.value(QStringLiteral("visibility")).toArray();
        QJsonArray hPrecip = hourly.value(QStringLiteral("precipitation")).toArray();
        QJsonArray hFeels = hourly.value(QStringLiteral("apparent_temperature")).toArray();
        QJsonArray hHumidity = hourly.value(QStringLiteral("relative_humidity_2m")).toArray();
        QJsonArray hPressure = hourly.value(QStringLiteral("pressure_msl")).toArray();
        QJsonArray hUv = hourly.value(QStringLiteral("uv_index")).toArray();
        QJsonArray hWind = hourly.value(QStringLiteral("wind_speed_10m")).toArray();
        QJsonArray hGustH = hourly.value(QStringLiteral("wind_gusts_10m")).toArray();
        QJsonArray hWindDir = hourly.value(QStringLiteral("wind_direction_10m")).toArray();
        QJsonArray hCloud = hourly.value(QStringLiteral("cloud_cover")).toArray();
        QJsonArray hRain = hourly.value(QStringLiteral("rain")).toArray();
        QJsonArray hShowers = hourly.value(QStringLiteral("showers")).toArray();
        QJsonArray hSnow = hourly.value(QStringLiteral("snowfall")).toArray();
        QJsonArray hCloudLow = hourly.value(QStringLiteral("cloud_cover_low")).toArray();
        QJsonArray hCloudMid = hourly.value(QStringLiteral("cloud_cover_mid")).toArray();
        QJsonArray hCloudHigh = hourly.value(QStringLiteral("cloud_cover_high")).toArray();
        QJsonArray hFreezing = hourly.value(QStringLiteral("freezing_level_height")).toArray();
        QJsonArray hCape = hourly.value(QStringLiteral("cape")).toArray();
        QJsonArray hRadiation = hourly.value(QStringLiteral("shortwave_radiation")).toArray();
        QJsonArray hSnowDepth = hourly.value(QStringLiteral("snow_depth")).toArray();
        QString hourKey = nowIso.left(13); // "yyyy-MM-ddTHH"
        int start = 0;
        for (int i = 0; i < hTime.size(); ++i)
            if (hTime.at(i).toString().left(13) >= hourKey) { start = i; break; }
        QVariantList hours;
        for (int i = start; i < qMin(start + 24, int(hTime.size())); ++i) {
            int hc = int(at(hCode, i));
            QVariantMap hour{
                {QStringLiteral("label"),
                 i == start ? QStringLiteral("Now") : timeOf(hTime.at(i).toString())},
                {QStringLiteral("temp"), at(hTemp, i)},
                {QStringLiteral("code"), hc},
                {QStringLiteral("kind"), kindFor(hc)},
                {QStringLiteral("condition"), conditionFor(hc)},
                {QStringLiteral("precipProb"), int(at(hProb, i))},
                {QStringLiteral("precip"), at(hPrecip, i)},
                {QStringLiteral("feels"), at(hFeels, i)},
                {QStringLiteral("humidity"), int(at(hHumidity, i))},
                {QStringLiteral("uv"),
                 i < hUv.size() && !hUv.at(i).isNull()
                     ? hUv.at(i).toDouble() : -1.0},
                {QStringLiteral("wind"), at(hWind, i)},
                {QStringLiteral("gust"), at(hGustH, i)},
                {QStringLiteral("windDir"), at(hWindDir, i)},
                {QStringLiteral("dewPoint"), at(hDew, i)},
                {QStringLiteral("visibilityKm"),
                 i < hVis.size() && !hVis.at(i).isNull()
                     ? hVis.at(i).toDouble() / 1000.0 : -1.0},
                {QStringLiteral("isDay"), at(hDay, i, 1) > 0.5},
                {QStringLiteral("hour"),
                 timeOf(hTime.at(i).toString()).left(2).toInt()}};
            // Optional hourly fields: key present only when the
            // API reported a value for this hour.
            auto putOpt = [&hour](const char* key,
                                  const QJsonArray& arr, int idx) {
                if (idx < arr.size() && !arr.at(idx).isNull())
                    hour[QString::fromLatin1(key)] =
                        arr.at(idx).toDouble();
            };
            putOpt("cloud", hCloud, i);
            putOpt("pressure", hPressure, i);
            putOpt("rain", hRain, i);
            putOpt("showers", hShowers, i);
            putOpt("snowfall", hSnow, i);
            putOpt("cloudLow", hCloudLow, i);
            putOpt("cloudMid", hCloudMid, i);
            putOpt("cloudHigh", hCloudHigh, i);
            putOpt("freezingLevel", hFreezing, i);
            putOpt("cape", hCape, i);
            putOpt("radiation", hRadiation, i);
            if (i < hSnowDepth.size() && !hSnowDepth.at(i).isNull())
                hour[QStringLiteral("snowDepthCm")] =
                    hSnowDepth.at(i).toDouble() * 100.0; // m -> cm
            hours << hour;
        }
        p[QStringLiteral("hourly")] = hours;
        p[QStringLiteral("dewPoint")] = at(hDew, start);
        p[QStringLiteral("visibility")] =
            start < hVis.size() && !hVis.at(start).isNull()
                ? hVis.at(start).toDouble() / 1000.0 : -1.0; // metres -> km

        // Daily: 7 days with range, sun times, UV and precipitation.
        QJsonArray dTime = daily.value(QStringLiteral("time")).toArray();
        QJsonArray dHi = daily.value(QStringLiteral("temperature_2m_max")).toArray();
        QJsonArray dLo = daily.value(QStringLiteral("temperature_2m_min")).toArray();
        QJsonArray dCode = daily.value(QStringLiteral("weather_code")).toArray();
        QJsonArray dSunrise = daily.value(QStringLiteral("sunrise")).toArray();
        QJsonArray dSunset = daily.value(QStringLiteral("sunset")).toArray();
        QJsonArray dUv = daily.value(QStringLiteral("uv_index_max")).toArray();
        QJsonArray dPrecip = daily.value(QStringLiteral("precipitation_sum")).toArray();
        QJsonArray dProb = daily.value(QStringLiteral("precipitation_probability_max")).toArray();
        QJsonArray dWind = daily.value(QStringLiteral("wind_speed_10m_max")).toArray();
        QJsonArray dGustMax = daily.value(QStringLiteral("wind_gusts_10m_max")).toArray();
        QJsonArray dSnowSum = daily.value(QStringLiteral("snowfall_sum")).toArray();
        QJsonArray dFeelsHi = daily.value(QStringLiteral("apparent_temperature_max")).toArray();
        QJsonArray dFeelsLo = daily.value(QStringLiteral("apparent_temperature_min")).toArray();
        QJsonArray dDaylight = daily.value(QStringLiteral("daylight_duration")).toArray();
        QJsonArray dSunshine = daily.value(QStringLiteral("sunshine_duration")).toArray();
        QJsonArray dRainSum = daily.value(QStringLiteral("rain_sum")).toArray();
        QJsonArray dShowersSum = daily.value(QStringLiteral("showers_sum")).toArray();
        QJsonArray dPrecipHours = daily.value(QStringLiteral("precipitation_hours")).toArray();
        QJsonArray dWindDirDom = daily.value(QStringLiteral("wind_direction_10m_dominant")).toArray();
        QJsonArray dEt0 = daily.value(QStringLiteral("et0_fao_evapotranspiration")).toArray();
        QJsonArray dMeanTemp = daily.value(QStringLiteral("temperature_2m_mean")).toArray();
        QVariantList days;
        for (int d = 0; d < dTime.size(); ++d) {
            int dc = int(at(dCode, d));
            QDate date = QDate::fromString(dTime.at(d).toString(),
                                           QStringLiteral("yyyy-MM-dd"));
            QVariantMap dayMap{
                {QStringLiteral("day"),
                 d == 0 ? QStringLiteral("Today")
                        : date.toString(QStringLiteral("ddd"))},
                {QStringLiteral("date"), dTime.at(d).toString()},
                {QStringLiteral("hi"), at(dHi, d)},
                {QStringLiteral("lo"), at(dLo, d)},
                {QStringLiteral("code"), dc},
                {QStringLiteral("kind"), kindFor(dc)},
                {QStringLiteral("condition"), conditionFor(dc)},
                {QStringLiteral("precipProb"), int(at(dProb, d))},
                {QStringLiteral("precipSum"), at(dPrecip, d)},
                {QStringLiteral("uvMax"), at(dUv, d)},
                {QStringLiteral("sunrise"), timeOf(dSunrise.at(d).toString())},
                {QStringLiteral("sunset"), timeOf(dSunset.at(d).toString())},
                {QStringLiteral("windMax"), at(dWind, d)}};
            auto putDay = [&dayMap](const char* key,
                                    const QJsonArray& arr, int idx,
                                    double scale = 1.0) {
                if (idx < arr.size() && !arr.at(idx).isNull())
                    dayMap[QString::fromLatin1(key)] =
                        arr.at(idx).toDouble() * scale;
            };
            putDay("gustMax", dGustMax, d);
            putDay("snowSum", dSnowSum, d);
            putDay("feelsHi", dFeelsHi, d);
            putDay("feelsLo", dFeelsLo, d);
            putDay("daylightHours", dDaylight, d, 1.0 / 3600.0);
            putDay("sunshineHours", dSunshine, d, 1.0 / 3600.0);
            putDay("rainSum", dRainSum, d);
            putDay("showersSum", dShowersSum, d);
            putDay("precipHours", dPrecipHours, d);
            putDay("windDirDominant", dWindDirDom, d);
            putDay("et0", dEt0, d);
            putDay("meanTemp", dMeanTemp, d);
            days << dayMap;
        }
        p[QStringLiteral("daily")] = days;
        if (!days.isEmpty()) {
            QVariantMap today = days.first().toMap();
            p[QStringLiteral("hi")] = today.value(QStringLiteral("hi"));
            p[QStringLiteral("lo")] = today.value(QStringLiteral("lo"));
            p[QStringLiteral("uvMax")] = today.value(QStringLiteral("uvMax"));
            p[QStringLiteral("sunrise")] = today.value(QStringLiteral("sunrise"));
            p[QStringLiteral("sunset")] = today.value(QStringLiteral("sunset"));
        }
        // Derived metrics (src/derived.*) from the measurements
        // just fetched. A metric outside its formula's domain is
        // removed, never zero-filled, so a place that cools down
        // stops claiming a heat index. fetchedAt is the real fetch
        // instant (epoch seconds) for the honest cache age.
        p[QStringLiteral("fetchedAt")] =
            double(QDateTime::currentSecsSinceEpoch());
        {
            using namespace weatherderived;
            auto setOpt = [&p](const char* key,
                               std::optional<double> v) {
                if (v) p[QString::fromLatin1(key)] = *v;
                else p.remove(QString::fromLatin1(key));
            };
            const double tempC = p.value(QStringLiteral("temp")).toDouble();
            const double rh = p.value(QStringLiteral("humidity")).toDouble();
            const double windKmh = p.value(QStringLiteral("wind")).toDouble();
            setOpt("heatIndex", heatIndexC(tempC, rh));
            setOpt("windChill", windChillC(tempC, windKmh));
            setOpt("wetBulb", wetBulbC(tempC, rh));
            setOpt("absHumidity", absoluteHumidityGm3(tempC, rh));
            QString driver = feelsLikeDriver(tempC, rh, windKmh);
            if (driver.isEmpty()) p.remove(QStringLiteral("feelsDriver"));
            else p[QStringLiteral("feelsDriver")] = driver;
            p[QStringLiteral("dewComfort")] = dewPointComfort(
                p.value(QStringLiteral("dewPoint")).toDouble());
            p[QStringLiteral("beaufort")] = beaufort(windKmh);
            p[QStringLiteral("beaufortLabel")] = beaufortLabel(windKmh);
            p[QStringLiteral("cloudWord")] = cloudCoverWord(
                p.value(QStringLiteral("cloudCover")).toDouble());
            p[QStringLiteral("visibilityWord")] = visibilityCategory(
                p.value(QStringLiteral("visibility")).toDouble());
            if (p.contains(QStringLiteral("uvMax"))) {
                double uv = p.value(QStringLiteral("uvMax")).toDouble();
                p[QStringLiteral("uvCategory")] = uvCategory(uv);
                p[QStringLiteral("uvAdvice")] = uvAdvice(uv);
            }
            // 3 h pressure tendency from the hourly series.
            QVariantList pressureSeries;
            for (int i = 0; i < hPressure.size(); ++i)
                pressureSeries << (hPressure.at(i).isNull()
                                       ? QVariant()
                                       : QVariant(hPressure.at(i).toDouble()));
            auto trend = seriesDelta(pressureSeries, start, 3);
            setOpt("pressureTrend3h", trend);
            if (trend)
                p[QStringLiteral("pressureTrendWord")] =
                    pressureTrendWord(*trend);
            else
                p.remove(QStringLiteral("pressureTrendWord"));
            // Daylight span from today's sun times.
            auto daylight = daylightMinutes(
                p.value(QStringLiteral("sunrise")).toString(),
                p.value(QStringLiteral("sunset")).toString());
            if (daylight)
                p[QStringLiteral("daylightMinutes")] = *daylight;
            else
                p.remove(QStringLiteral("daylightMinutes"));
            QString noon = solarNoon(
                p.value(QStringLiteral("sunrise")).toString(),
                p.value(QStringLiteral("sunset")).toString());
            if (noon.isEmpty()) p.remove(QStringLiteral("solarNoon"));
            else p[QStringLiteral("solarNoon")] = noon;
            // Next-24 h precipitation outlook + week insights.
            PrecipOutlook outlook = precipOutlook(hours);
            p[QStringLiteral("precipPeakProb")] = outlook.peakProb;
            p[QStringLiteral("precipPeakLabel")] = outlook.peakLabel;
            p[QStringLiteral("precipFirstLikely")] =
                outlook.firstLikelyLabel;
            setOpt("precipNext24Mm", outlook.totalMm);
            p[QStringLiteral("precipWetHours")] = outlook.wetHours;
            WeekInsights week = weekInsights(days);
            p[QStringLiteral("weekWarmestDay")] = week.warmestDay;
            p[QStringLiteral("weekColdestDay")] = week.coldestDay;
            p[QStringLiteral("weekWettestDay")] = week.wettestDay;
            setOpt("weekAvgHi", week.avgHiC);
            setOpt("weekAvgLo", week.avgLoC);
            setOpt("weekPrecipMm", week.totalPrecipMm);
            // Hourly outlooks from the same next-24 h list.
            UvOutlook uvOut = uvOutlook(hours);
            setOpt("uvPeak", uvOut.peak);
            p[QStringLiteral("uvPeakLabel")] = uvOut.peakLabel;
            p[QStringLiteral("uvProtectFrom")] = uvOut.protectFrom;
            p[QStringLiteral("uvProtectUntil")] = uvOut.protectUntil;
            TempOutlook tempOut = tempOutlook(hours);
            setOpt("tempMin24", tempOut.minTempC);
            setOpt("tempMax24", tempOut.maxTempC);
            p[QStringLiteral("tempMin24Label")] = tempOut.minLabel;
            p[QStringLiteral("tempMax24Label")] = tempOut.maxLabel;
            setOpt("feelsMin24", tempOut.minFeelsC);
            setOpt("feelsMax24", tempOut.maxFeelsC);
            WindOutlook windOut = windOutlook(hours);
            setOpt("gustPeak24", windOut.peakGustKmh);
            p[QStringLiteral("gustPeak24Label")] =
                windOut.peakGustLabel;
            p[QStringLiteral("gustPeak24Compass")] =
                windOut.peakGustCompass;
            p[QStringLiteral("fogRisk")] = fogOutlook(hours).word;
            p[QStringLiteral("frostRisk")] = frostOutlook(hours).word;
            RainStart rain = rainStart(hours);
            p[QStringLiteral("rainStartInHours")] = rain.inHours;
            p[QStringLiteral("rainStartLabel")] = rain.label;
            // Astronomy for the place-local day (src/astro.*):
            // twilight phases, golden/blue hour, polar day/night,
            // moon phase + moonrise/moonset. Computed, labelled
            // approximate; absent crossings stay absent.
            QDate localDate = QDate::fromString(
                p.value(QStringLiteral("updated")).toString().left(10),
                QStringLiteral("yyyy-MM-dd"));
            const int utcOffset =
                p.value(QStringLiteral("utcOffset")).toInt();
            auto setStr = [&p](const char* key, const QString& v) {
                if (v.isEmpty()) p.remove(QString::fromLatin1(key));
                else p[QString::fromLatin1(key)] = v;
            };
            weatherastro::SunDay sun = weatherastro::sunDay(
                localDate, lat, lon, utcOffset);
            if (sun.valid) {
                setStr("civilDawn", sun.civilDawn);
                setStr("civilDusk", sun.civilDusk);
                setStr("nauticalDawn", sun.nauticalDawn);
                setStr("nauticalDusk", sun.nauticalDusk);
                setStr("astroDawn", sun.astroDawn);
                setStr("astroDusk", sun.astroDusk);
                setStr("goldenMorning", sun.goldenMorning);
                setStr("goldenEvening", sun.goldenEvening);
                setStr("blueMorning", sun.blueMorning);
                setStr("blueEvening", sun.blueEvening);
                setStr("polarState", sun.polar);
                setStr("nightKind", sun.nightKind);
                p[QStringLiteral("astroDaylightMinutes")] =
                    sun.daylightMinutes;
            }
            weatherastro::MoonDay moon = weatherastro::moonDay(
                localDate, lat, lon, utcOffset);
            if (moon.valid) {
                p[QStringLiteral("moonName")] = moon.phase.name;
                p[QStringLiteral("moonIllum")] =
                    qRound(moon.phase.illumination * 100.0);
                p[QStringLiteral("moonAge")] = moon.phase.ageDays;
                p[QStringLiteral("moonDistanceKm")] =
                    moon.phase.distanceKm;
                setStr("moonrise", moon.moonrise);
                setStr("moonset", moon.moonset);
                setStr("moonNote",
                       moon.alwaysUp
                           ? QStringLiteral("Moon stays up all day")
                           : moon.alwaysDown
                                 ? QStringLiteral(
                                       "Moon stays below the horizon today")
                                 : QString());
                p[QStringLiteral("nextFullMoon")] = moon.nextFullMoon;
                p[QStringLiteral("nextNewMoon")] = moon.nextNewMoon;
                setStr("moonDistanceWord",
                       moonDistanceWord(moon.phase.distanceKm));
            }
            // Second depth batch (src/derived.*): comfort/air,
            // next-24 h outlooks, outdoor window, clothing.
            setOpt("humidex", humidexC(tempC, rh));
            if (p.contains(QStringLiteral("humidex")))
                p[QStringLiteral("humidexCategory")] = humidexCategory(
                    p.value(QStringLiteral("humidex")).toDouble());
            else
                p.remove(QStringLiteral("humidexCategory"));
            setOpt("vpdKpa", vapourPressureDeficitKpa(tempC, rh));
            if (p.contains(QStringLiteral("vpdKpa")))
                p[QStringLiteral("vpdWord")] = vpdWord(
                    p.value(QStringLiteral("vpdKpa")).toDouble());
            else
                p.remove(QStringLiteral("vpdWord"));
            setOpt("frostPoint", frostPointC(
                p.value(QStringLiteral("dewPoint")).toDouble()));
            setOpt("gustFactor", gustFactor(
                windKmh, p.value(QStringLiteral("gusts")).toDouble()));
            if (p.contains(QStringLiteral("gustFactor")))
                p[QStringLiteral("gustiness")] = gustinessWord(
                    p.value(QStringLiteral("gustFactor")).toDouble());
            else
                p.remove(QStringLiteral("gustiness"));
            if (p.contains(QStringLiteral("surfacePressure")))
                setOpt("densityAltitudeM", densityAltitudeM(
                    p.value(QStringLiteral("surfacePressure"))
                        .toDouble(), tempC));
            else
                p.remove(QStringLiteral("densityAltitudeM"));
            if (p.contains(QStringLiteral("hi"))
                && p.contains(QStringLiteral("lo"))) {
                setOpt("diurnalRange", diurnalRangeC(
                    p.value(QStringLiteral("hi")).toDouble(),
                    p.value(QStringLiteral("lo")).toDouble()));
                if (p.contains(QStringLiteral("diurnalRange")))
                    p[QStringLiteral("diurnalRangeWord")] =
                        diurnalRangeWord(p.value(
                            QStringLiteral("diurnalRange")).toDouble());
            }
            if (!days.isEmpty()) {
                QVariantMap today = days.first().toMap();
                if (today.contains(QStringLiteral("sunshineHours"))
                    && today.contains(QStringLiteral("daylightHours")))
                    setOpt("sunshineFraction", sunshineFraction(
                        today.value(QStringLiteral("sunshineHours"))
                            .toDouble() * 3600.0,
                        today.value(QStringLiteral("daylightHours"))
                            .toDouble() * 3600.0));
                else
                    p.remove(QStringLiteral("sunshineFraction"));
                if (today.contains(QStringLiteral("et0"))) {
                    p[QStringLiteral("et0")] =
                        today.value(QStringLiteral("et0"));
                    p[QStringLiteral("et0Word")] = et0Word(
                        today.value(QStringLiteral("et0")).toDouble());
                } else {
                    p.remove(QStringLiteral("et0"));
                    p.remove(QStringLiteral("et0Word"));
                }
            }
            if (days.size() > 1 && p.contains(QStringLiteral("hi"))) {
                QVariantMap tomorrow = days.at(1).toMap();
                if (tomorrow.contains(QStringLiteral("hi")))
                    p[QStringLiteral("tomorrowHiDelta")] =
                        tomorrow.value(QStringLiteral("hi")).toDouble()
                        - p.value(QStringLiteral("hi")).toDouble();
                if (tomorrow.contains(QStringLiteral("lo"))
                    && p.contains(QStringLiteral("lo")))
                    p[QStringLiteral("tomorrowLoDelta")] =
                        tomorrow.value(QStringLiteral("lo")).toDouble()
                        - p.value(QStringLiteral("lo")).toDouble();
            }
            if (!hours.isEmpty()) {
                QVariantMap nowHour = hours.first().toMap();
                if (nowHour.contains(QStringLiteral("cloudLow"))
                    && nowHour.contains(QStringLiteral("cloudMid"))
                    && nowHour.contains(QStringLiteral("cloudHigh")))
                    setStr("cloudLayerWord", cloudLayerWord(
                        nowHour.value(QStringLiteral("cloudLow"))
                            .toDouble(),
                        nowHour.value(QStringLiteral("cloudMid"))
                            .toDouble(),
                        nowHour.value(QStringLiteral("cloudHigh"))
                            .toDouble()));
                else
                    p.remove(QStringLiteral("cloudLayerWord"));
            }
            TrendOutlook tempTrend = tempTrendOutlook(hours);
            setOpt("tempDelta3h", tempTrend.delta3hC);
            setOpt("tempDelta6h", tempTrend.delta6hC);
            setStr("tempTrendWord", tempTrend.word);
            RangeOutlook hum = humidityOutlook(hours);
            setOpt("humidityMin24", hum.min);
            setOpt("humidityMax24", hum.max);
            RangeOutlook pres = pressureOutlook(hours);
            setOpt("pressureMin24", pres.min);
            setOpt("pressureMax24", pres.max);
            RangeOutlook cloud = cloudOutlook(hours);
            setOpt("cloudMean24", cloud.mean);
            p[QStringLiteral("cloudClearestLabel")] = cloud.minLabel;
            PrecipTypeOutlook ptype = precipTypeOutlook(hours);
            setOpt("rainNext24Mm", ptype.rainMm);
            setOpt("showersNext24Mm", ptype.showersMm);
            setOpt("snowNext24Cm", ptype.snowCm);
            p[QStringLiteral("snowHours24")] = ptype.snowHours;
            setStr("precipDominantType", ptype.dominant);
            CapeOutlook cape = capeOutlook(hours);
            setOpt("capePeak", cape.peakJkg);
            p[QStringLiteral("capePeakLabel")] = cape.peakLabel;
            setStr("capeCategory", cape.category);
            FreezingOutlook freezing = freezingOutlook(
                hours, p.value(QStringLiteral("elevation")).toDouble());
            setOpt("freezingMinM", freezing.minM);
            setOpt("freezingMaxM", freezing.maxM);
            setStr("freezingWord", freezing.word);
            RadiationOutlook radiation = radiationOutlook(hours);
            setOpt("radiationPeak", radiation.peakWm2);
            p[QStringLiteral("radiationPeakLabel")] =
                radiation.peakLabel;
            setOpt("radiationTotalWh", radiation.totalWhM2);
            OutdoorWindow window = bestOutdoorWindow(hours);
            if (window.score >= 0) {
                p[QStringLiteral("bestWindowFrom")] = window.fromLabel;
                p[QStringLiteral("bestWindowUntil")] = window.untilLabel;
                p[QStringLiteral("bestWindowScore")] = window.score;
                p[QStringLiteral("bestWindowWord")] = window.word;
            } else {
                for (const char* k : {"bestWindowFrom",
                                      "bestWindowUntil",
                                      "bestWindowScore",
                                      "bestWindowWord"})
                    p.remove(QString::fromLatin1(k));
            }
            setStr("clothingAdvice", clothingAdvice(
                p.value(QStringLiteral("feels")).toDouble(), windKmh,
                p.value(QStringLiteral("precipPeakProb"), -1).toDouble(),
                p.contains(QStringLiteral("uvPeak"))
                    ? p.value(QStringLiteral("uvPeak")).toDouble()
                    : -1.0));
            p[QStringLiteral("weekWindiestDay")] = week.windiestDay;
            p[QStringLiteral("weekSunniestDay")] = week.sunniestDay;
            setOpt("weekSnowCm", week.totalSnowCm);
            setOpt("weekAvgDiurnal", week.avgDiurnalC);
            // Third depth batch: activity/health heuristics and
            // timing outlooks (src/derived.*), each stamped only
            // when its core inputs were reported.
            const double feelsC =
                p.value(QStringLiteral("feels")).toDouble();
            const double probPeak =
                p.value(QStringLiteral("precipPeakProb"), -1).toDouble();
            const double uvPeakVal =
                p.contains(QStringLiteral("uvPeak"))
                    ? p.value(QStringLiteral("uvPeak")).toDouble()
                    : -1.0;
            auto setScore = [&p](const char* scoreKey,
                                 const char* wordKey,
                                 const ActivityScore& a) {
                if (a.score >= 0) {
                    p[QString::fromLatin1(scoreKey)] = a.score;
                    p[QString::fromLatin1(wordKey)] = a.word;
                } else {
                    p.remove(QString::fromLatin1(scoreKey));
                    p.remove(QString::fromLatin1(wordKey));
                }
            };
            setScore("runScore", "runWord",
                     runningComfort(feelsC, rh, windKmh, probPeak,
                                    uvPeakVal));
            setScore("cycleScore", "cycleWord",
                     cyclingComfort(
                         feelsC, windKmh,
                         p.value(QStringLiteral("gusts")).toDouble(),
                         probPeak));
            setScore("laundryScore", "laundryWord",
                     laundryDrying(
                         tempC, rh, windKmh, probPeak,
                         p.value(QStringLiteral("cloudCover"),
                                 -1).toDouble()));
            setScore("starScore", "starWord",
                     stargazingOutlook(
                         hours,
                         p.contains(QStringLiteral("moonIllum"))
                             ? p.value(QStringLiteral("moonIllum"))
                                   .toDouble()
                             : -1.0));
            setStr("drivingRisk", drivingRiskWord(
                p.value(QStringLiteral("visibility"), -1).toDouble(),
                p.contains(QStringLiteral("precip"))
                    ? p.value(QStringLiteral("precip")).toDouble()
                    : -1.0,
                p.value(QStringLiteral("gusts"), -1).toDouble(),
                p.value(QStringLiteral("code"), -1).toInt()));
            setStr("gardenAdvice", gardeningAdvice(days));
            const double heatEff =
                p.contains(QStringLiteral("heatIndex"))
                    ? p.value(QStringLiteral("heatIndex")).toDouble()
                    : feelsC;
            setStr("heatHealth", heatHealthCategory(heatEff));
            const double coldEff =
                p.contains(QStringLiteral("windChill"))
                    ? p.value(QStringLiteral("windChill")).toDouble()
                    : feelsC;
            setStr("coldStress", coldStressCategory(coldEff));
            if (p.contains(QStringLiteral("windChill")))
                setStr("windChillCategory", windChillCategory(
                    p.value(QStringLiteral("windChill")).toDouble()));
            else
                p.remove(QStringLiteral("windChillCategory"));
            setStr("humidityBand", humidityComfortBand(rh));
            if (p.contains(QStringLiteral("pressureTrend3h"))) {
                setOpt("pressureRate", pressureRateHpaPerHour(
                    p.value(QStringLiteral("pressureTrend3h"))
                        .toDouble()));
            } else {
                p.remove(QStringLiteral("pressureRate"));
            }
            if (auto burn = uvBurnMinutes(uvPeakVal))
                p[QStringLiteral("uvBurnMinutes")] = *burn;
            else
                p.remove(QStringLiteral("uvBurnMinutes"));
            RainStop rainStop = rainStopOutlook(hours);
            p[QStringLiteral("rainNow")] = rainStop.currentlyWet;
            p[QStringLiteral("rainStopInHours")] = rainStop.inHours;
            p[QStringLiteral("rainStopLabel")] = rainStop.label;
            DryWindow dry = longestDryWindow(hours);
            p[QStringLiteral("dryWindowHours")] = dry.hours;
            p[QStringLiteral("dryWindowFrom")] = dry.fromLabel;
            p[QStringLiteral("dryWindowUntil")] = dry.untilLabel;
            MorningOutlook morning = morningDewFrostOutlook(hours);
            setOpt("morningMinTemp", morning.minTempC);
            p[QStringLiteral("morningLabel")] = morning.minLabel;
            setStr("morningWord", morning.word);
            WeekendOutlook weekend = weekendOutlook(days);
            setStr("weekendLabel", weekend.label);
            setOpt("weekendAvgHi", weekend.avgHiC);
            setOpt("weekendAvgLo", weekend.avgLoC);
            setOpt("weekendPrecipMm", weekend.totalPrecipMm);
            if (weekend.maxPrecipProb >= 0)
                p[QStringLiteral("weekendMaxProb")] =
                    weekend.maxPrecipProb;
            else
                p.remove(QStringLiteral("weekendMaxProb"));
            setStr("weekendWord", weekend.word);
            if (auto change = daylightChangeMinutes(days))
                p[QStringLiteral("daylightChangeMinutes")] = *change;
            else
                p.remove(QStringLiteral("daylightChangeMinutes"));
            WarmRank rank = todayWarmRank(days);
            if (rank.rank > 0) {
                p[QStringLiteral("warmRank")] = rank.rank;
                p[QStringLiteral("warmRankTotal")] = rank.total;
            } else {
                p.remove(QStringLiteral("warmRank"));
                p.remove(QStringLiteral("warmRankTotal"));
            }
            if (p.contains(QStringLiteral("moonAge")))
                setStr("moonTrend", moonIlluminationTrend(
                    p.value(QStringLiteral("moonAge")).toDouble()));
            else
                p.remove(QStringLiteral("moonTrend"));
            // Fourth depth batch (src/derived.*).
            FeelsBreakdown fb = feelsLikeBreakdown(tempC, feelsC, rh, windKmh);
            setOpt("feelsDelta", fb.deltaC);
            setStr("feelsExplain", fb.explain);
            WindDistribution wd = windDirectionDistribution(hours);
            setStr("windDistDominant", wd.dominant);
            if (wd.sharePct >= 0) p[QStringLiteral("windDistShare")] = wd.sharePct;
            else p.remove(QStringLiteral("windDistShare"));
            setStr("windDistText", wd.text);
            setStr("precipTimeline", precipTypeTimeline(hours));
            SnowIceOutlook si = snowIceOutlook(hours);
            setOpt("snowDepthMaxCm", si.depthCm);
            setStr("snowIceWord", si.word);
            StormOutlook storm = thunderstormOutlook(hours);
            setStr("stormRisk", storm.risk);
            setStr("stormWord", storm.word);
            FogRefined fogR = fogRefinedOutlook(hours);
            setStr("fogAdvice", fogR.advice);
            if (!fogR.advice.isEmpty())
                p[QStringLiteral("lowVisHours")] = fogR.lowVisHours;
            else p.remove(QStringLiteral("lowVisHours"));
            UvRefined uvR = uvRefinedOutlook(hours);
            setStr("uvAdviceRefined", uvR.advice);
            if (!uvR.advice.isEmpty()) {
                p[QStringLiteral("uvHours3")] = uvR.hours3;
                p[QStringLiteral("uvHours6")] = uvR.hours6;
                p[QStringLiteral("uvHours8")] = uvR.hours8;
            } else {
                for (const char* k : {"uvHours3","uvHours6","uvHours8"})
                    p.remove(QString::fromLatin1(k));
            }
            TempAnomaly anom = temperatureAnomaly(days);
            setOpt("tempAnomaly", anom.deltaC);
            setStr("tempAnomalyWord", anom.word);
            setStr("forecastExtremes", forecastExtremesText(days));
            CommuteOutlook commute = commuteOutlook(hours);
            setStr("commuteMorning", commute.morning);
            setStr("commuteEvening", commute.evening);
            setStr("petHint", petCareHint(feelsC, rh, probPeak, uvPeakVal));
            setStr("plantHint", plantCareHint(days));
            if (p.contains(QStringLiteral("radiationTotalWh")))
                setOpt("solarKwhPerKwp", solarKwhPerKwp(
                    p.value(QStringLiteral("radiationTotalWh")).toDouble()));
            else p.remove(QStringLiteral("solarKwhPerKwp"));
            setStr("clothingLayers", clothingLayers(feelsC, windKmh, probPeak));
            setStr("umbrellaAdvice", umbrellaAdvice(
                probPeak,
                p.contains(QStringLiteral("precipNext24Mm"))
                    ? p.value(QStringLiteral("precipNext24Mm")).toDouble() : -1.0,
                p.value(QStringLiteral("gusts"), -1).toDouble()));
        }
        QVariantList merged =
            derivedAlerts(p, hourly, daily, start, m_windUnit,
                          m_precipUnit, m_distanceUnit, m_fahrenheit);
        for (const QVariant& v :
             p.value(QStringLiteral("alerts")).toList())
            if (v.toMap().value(QStringLiteral("official")).toBool())
                merged << v; // replaced by the NWS step below (US only)
        sortAlerts(merged);
        p[QStringLiteral("alerts")] = merged;
        m_places[idx] = p;
        m_error.clear();
        save(); // snapshot for an honest offline start
        emit changed();
        // Real air quality from Open-Meteo's air-quality API; failure
        // leaves aqi absent and the UI says so — never invented.
        QUrl aqUrl(QStringLiteral("https://air-quality-api.open-meteo.com/v1/air-quality"));
        QUrlQuery aq;
        aq.addQueryItem(QStringLiteral("latitude"), QString::number(lat, 'f', 4));
        aq.addQueryItem(QStringLiteral("longitude"), QString::number(lon, 'f', 4));
        aq.addQueryItem(QStringLiteral("current"),
                        QStringLiteral("us_aqi,european_aqi,pm2_5,pm10,"
                                       "carbon_monoxide,"
                                       "nitrogen_dioxide,"
                                       "sulphur_dioxide,ozone,dust"));
        // Pollen is CAMS hourly, Europe only; outside coverage the
        // values come back null and pollen stays absent (the UI
        // says not reported, never "none").
        aq.addQueryItem(QStringLiteral("hourly"),
                        QStringLiteral("alder_pollen,birch_pollen,"
                                       "grass_pollen,mugwort_pollen,"
                                       "olive_pollen,ragweed_pollen"));
        aq.addQueryItem(QStringLiteral("forecast_days"),
                        QStringLiteral("1"));
        aq.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
        aqUrl.setQuery(aq);
        beginRequest();
        QNetworkReply* aqReply = m_net.get(requestFor(aqUrl));
        weatherbody::guardReply(aqReply);
        connect(aqReply, &QNetworkReply::finished, this, [this, aqReply, lat, lon] {
            aqReply->deleteLater(); endRequest();
            if (aqReply->error() != QNetworkReply::NoError) {
                fetchNwsAlerts(lat, lon); return;
            }
            QJsonObject aqRoot =
                QJsonDocument::fromJson(aqReply->readAll()).object();
            QJsonObject cur =
                aqRoot.value(QStringLiteral("current")).toObject();
            if (cur.isEmpty() || cur.value(QStringLiteral("us_aqi")).isNull()) {
                fetchNwsAlerts(lat, lon); return;
            }
            for (int i = 0; i < m_places.size(); ++i) {
                QVariantMap pp = m_places.at(i).toMap();
                if (pp.value(QStringLiteral("lat")).toDouble() == lat
                    && pp.value(QStringLiteral("lon")).toDouble() == lon) {
                    pp[QStringLiteral("aqi")] = int(cur.value(QStringLiteral("us_aqi")).toDouble());
                    pp[QStringLiteral("aqiEu")] = int(cur.value(QStringLiteral("european_aqi")).toDouble());
                    pp[QStringLiteral("pm25")] = cur.value(QStringLiteral("pm2_5")).toDouble();
                    pp[QStringLiteral("pm10")] = cur.value(QStringLiteral("pm10")).toDouble();
                    // Gases/dust (µg/m³) + European AQI band +
                    // dominant pollutant vs WHO guidelines
                    // (derived comparison, labelled in the UI).
                    {
                        QVariantMap byName;
                        auto gas = [&](const char* apiKey,
                                       const char* storeKey,
                                       const char* display) {
                            QJsonValue v = cur.value(
                                QString::fromLatin1(apiKey));
                            if (!v.isNull() && v.isDouble()) {
                                pp[QString::fromLatin1(storeKey)] =
                                    v.toDouble();
                                if (display)
                                    byName[QString::fromLatin1(
                                        display)] = v.toDouble();
                            } else {
                                pp.remove(
                                    QString::fromLatin1(storeKey));
                            }
                        };
                        gas("pm2_5", "pm25", "PM2.5");
                        gas("pm10", "pm10", "PM10");
                        gas("nitrogen_dioxide", "no2",
                            "Nitrogen dioxide");
                        gas("sulphur_dioxide", "so2",
                            "Sulphur dioxide");
                        gas("ozone", "ozone", "Ozone");
                        gas("carbon_monoxide", "co",
                            "Carbon monoxide");
                        gas("dust", "dust", nullptr);
                        weatherderived::PollutantReading dom =
                            weatherderived::dominantPollutant(byName);
                        if (dom.valueUgM3) {
                            pp[QStringLiteral("dominantPollutant")] =
                                dom.name;
                            pp[QStringLiteral(
                                "dominantPollutantValue")] =
                                *dom.valueUgM3;
                            pp[QStringLiteral(
                                "dominantPollutantRatio")] =
                                *dom.ratioToWho;
                        } else {
                            pp.remove(QStringLiteral(
                                "dominantPollutant"));
                            pp.remove(QStringLiteral(
                                "dominantPollutantValue"));
                            pp.remove(QStringLiteral(
                                "dominantPollutantRatio"));
                        }
                        QString aqAdvice = weatherderived::
                            aqiHealthAdvice(pp.value(
                                QStringLiteral("aqi")).toDouble());
                        if (aqAdvice.isEmpty())
                            pp.remove(QStringLiteral("aqiAdvice"));
                        else
                            pp[QStringLiteral("aqiAdvice")] = aqAdvice;
                        QString eaCat = weatherderived::
                            europeanAqiCategory(
                                pp.value(QStringLiteral("aqiEu"))
                                    .toDouble());
                        if (eaCat.isEmpty())
                            pp.remove(QStringLiteral(
                                "europeanAqiCategory"));
                        else
                            pp[QStringLiteral(
                                "europeanAqiCategory")] = eaCat;
                    }
                    // Dominant pollen at the current local hour.
                    QJsonObject aqHourly = aqRoot
                        .value(QStringLiteral("hourly")).toObject();
                    QJsonArray aqTimes = aqHourly
                        .value(QStringLiteral("time")).toArray();
                    QString aqHourKey = cur
                        .value(QStringLiteral("time")).toString().left(13);
                    int aqIdx = -1;
                    for (int h = 0; h < aqTimes.size(); ++h)
                        if (aqTimes.at(h).toString().left(13) >= aqHourKey) {
                            aqIdx = h; break;
                        }
                    QVariantMap pollenByType;
                    const QPair<const char*, const char*> pollenTypes[] = {
                        {"alder_pollen", "Alder"}, {"birch_pollen", "Birch"},
                        {"grass_pollen", "Grass"},
                        {"mugwort_pollen", "Mugwort"},
                        {"olive_pollen", "Olive"},
                        {"ragweed_pollen", "Ragweed"}};
                    if (aqIdx >= 0) {
                        for (const auto& t : pollenTypes) {
                            QJsonArray vals = aqHourly.value(
                                QString::fromLatin1(t.first)).toArray();
                            if (aqIdx < vals.size()
                                && !vals.at(aqIdx).isNull())
                                pollenByType[QString::fromLatin1(t.second)] =
                                    vals.at(aqIdx).toDouble();
                        }
                    }
                    weatherderived::PollenReading pollen =
                        weatherderived::dominantPollen(pollenByType);
                    if (pollen.value) {
                        pp[QStringLiteral("pollenType")] = pollen.type;
                        pp[QStringLiteral("pollenValue")] = *pollen.value;
                        pp[QStringLiteral("pollenCategory")] =
                            pollen.category;
                    } else {
                        pp.remove(QStringLiteral("pollenType"));
                        pp.remove(QStringLiteral("pollenValue"));
                        pp.remove(QStringLiteral("pollenCategory"));
                    }
                    // Peak dominant pollen across the reported
                    // day (same CAMS hourly arrays); absent
                    // outside coverage, like the current reading.
                    {
                        QString peakType, peakLabel;
                        double peakValue = -1.0;
                        for (int h = 0; h < aqTimes.size(); ++h) {
                            QVariantMap byType;
                            for (const auto& t : pollenTypes) {
                                QJsonArray vals = aqHourly.value(
                                    QString::fromLatin1(t.first))
                                    .toArray();
                                if (h < vals.size()
                                    && !vals.at(h).isNull())
                                    byType[QString::fromLatin1(
                                        t.second)] =
                                        vals.at(h).toDouble();
                            }
                            weatherderived::PollenReading hour =
                                weatherderived::dominantPollen(byType);
                            if (hour.value
                                && *hour.value > peakValue) {
                                peakValue = *hour.value;
                                peakType = hour.type;
                                peakLabel = timeOf(
                                    aqTimes.at(h).toString());
                            }
                        }
                        if (peakValue >= 0.0) {
                            pp[QStringLiteral("pollenPeakType")] =
                                peakType;
                            pp[QStringLiteral("pollenPeakValue")] =
                                peakValue;
                            pp[QStringLiteral("pollenPeakLabel")] =
                                peakLabel;
                        } else {
                            pp.remove(QStringLiteral(
                                "pollenPeakType"));
                            pp.remove(QStringLiteral(
                                "pollenPeakValue"));
                            pp.remove(QStringLiteral(
                                "pollenPeakLabel"));
                        }
                    }
                    m_places[i] = pp; save(); emit changed();
                    fetchNwsAlerts(lat, lon); return;
                }
            }
            finishFetch(); // place removed mid-flight; release the slot
        });
    });
}

// ---- Current location ----------------------------------------------
// System fix first (GeoClue2, system bus): GetClient -> set
// DesktopId + RequestedAccuracyLevel, Start(), then LocationUpdated
// (or the cached Location property) gives the fix. Any system
// failure — no service, no source (VMs have no Wi-Fi scan and the
// old Mozilla location service is gone), refusal, timeout, an
// unusable fix — falls through to an approximate location from the
// internet connection (ipwho.is, then ipapi.co; both keyless),
// labelled approximate in the sidebar, hero and note. Only when
// that also fails does the user see a note, in plain language
// (src/location.*), with any last-known place kept on screen and
// manual city search as the way forward. Raw D-Bus/HTTP errors
// are never shown.

int WeatherBackend::findPlace(double lat, double lon) const {
    for (int i = 0; i < m_places.size(); ++i) {
        QVariantMap p = m_places.at(i).toMap();
        if (p.value(QStringLiteral("lat")).toDouble() == lat
            && p.value(QStringLiteral("lon")).toDouble() == lon)
            return i;
    }
    return -1;
}

namespace {
QDBusMessage geoClueCall(const QString& path, const QString& iface,
                         const QString& method) {
    return QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.GeoClue2"), path, iface, method);
}
} // namespace

void WeatherBackend::stopLocationClient() {
    m_locationTimer.stop();
    if (m_clientPath.isEmpty()) return;
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.disconnect(QStringLiteral("org.freedesktop.GeoClue2"), m_clientPath,
                   QStringLiteral("org.freedesktop.GeoClue2.Client"),
                   QStringLiteral("LocationUpdated"), this,
                   SLOT(onLocationUpdated(QDBusObjectPath,QDBusObjectPath)));
    // Stop, but keep the client object for the next session:
    // DeleteClient followed by an immediate GetClient races (the
    // manager can return the client that is being deleted, and the
    // delete then kills the new session). GeoClue2 removes the
    // client itself when this connection closes.
    bus.asyncCall(geoClueCall(m_clientPath,
                              QStringLiteral("org.freedesktop.GeoClue2.Client"),
                              QStringLiteral("Stop")));
}

int WeatherBackend::currentLocationIndex() const {
    for (int i = 0; i < m_places.size(); ++i)
        if (m_places.at(i).toMap()
                .value(QStringLiteral("isCurrentLocation")).toBool())
            return i;
    return -1;
}

// Total failure: system fix and approximate lookup both failed.
// Plain language only; a last-known place stays selected.
void WeatherBackend::locationFailed(weatherlocation::Failure failure,
                                    int generation) {
    if (!m_locating) return; // e.g. a queued timeout after success
    if (generation != m_locationGeneration) return; // stale session
    ++m_locationGeneration; // invalidate its pending watchers
    stopLocationClient();
    m_locating = false;
    m_locationReading = false;
    m_locationNote = weatherlocation::failureNote(
        failure, currentLocationIndex() >= 0);
    emit changed();
}

// The system could not produce a fix. That is the normal case in
// a VM, not an error worth showing: try the approximate lookup.
void WeatherBackend::geoClueFailed(weatherlocation::Failure failure,
                                   int generation) {
    if (!m_locating || generation != m_locationGeneration) return;
    stopLocationClient();
    m_locationReading = false;
    startIpFallback(failure, generation, false);
}

void WeatherBackend::startIpFallback(weatherlocation::Failure failure,
                                     int generation,
                                     bool secondService) {
    if (!m_locating || generation != m_locationGeneration) return;
    // Two independent keyless services, tried in order; either one
    // answering is enough. The reply shape is parsed strictly in
    // src/location.* — a drifted or error shape is no fix at all.
    const QUrl url(secondService
                       ? QStringLiteral("https://ipapi.co/json/")
                       : QStringLiteral("https://ipwho.is/"));
    QNetworkRequest req = requestFor(url);
    req.setTransferTimeout(8000);
    QNetworkReply* reply = m_net.get(req);
    weatherbody::guardReply(reply);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, failure, generation, secondService] {
        reply->deleteLater();
        if (!m_locating || generation != m_locationGeneration)
            return;
        std::optional<weatherlocation::Fix> fix;
        if (reply->error() == QNetworkReply::NoError) {
            QJsonObject root =
                QJsonDocument::fromJson(reply->readAll()).object();
            fix = secondService
                ? weatherlocation::parseIpApi(root)
                : weatherlocation::parseIpWho(root);
        }
        if (!fix) {
            if (!secondService) {
                startIpFallback(failure, generation, true);
                return;
            }
            // Keep the more actionable reason: a permission refusal
            // is worth naming; otherwise the network is the story.
            locationFailed(
                failure == weatherlocation::Failure::PermissionDenied
                    ? failure
                    : weatherlocation::Failure::Network,
                generation);
            return;
        }
        ++m_locationGeneration; // session done; stale watchers die
        m_locating = false;
        m_locationReading = false;
        m_locationNote =
            failure == weatherlocation::Failure::PermissionDenied
                ? weatherlocation::permissionNote()
                : weatherlocation::approximateNote();
        applyLocationFix(*fix, QString(), QDateTime::currentDateTime(),
                         false);
    });
}

namespace {
// Security batch910: Settings Privacy > Location Services master
// switch. Settings enforces OFF only against the flatpak
// permission ledger; native Weather never read the switch, so a
// Current Location tap still took a GeoClue2 fix and, on failure,
// disclosed the connection to the ipwho.is/ipapi.co approximate
// lookup. Mirror Settings' privacyMasterOn() exactly: shared
// store first, legacy Settings-local copy second, default on.
bool locationServicesMasterOn() {
    const QString key = QStringLiteral("customize/privacy-cap-allow-apps-to-request-app-location-services");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       + key.mid(10),
                   true)
        .toBool();
}
} // namespace

void WeatherBackend::useCurrentLocation() {
    if (m_locating) return;
    if (!locationServicesMasterOn()) {
        // Master OFF: no system fix, no approximate lookup, no
        // network disclosure -- refuse before any of it starts.
        m_locationNote = weatherlocation::locationMasterOffNote();
        emit changed();
        return;
    }
    const int generation = ++m_locationGeneration;
    // Cached last location, shown instantly: selecting it now means
    // the tap always lands somewhere real while the fresh fix is
    // fetched behind it, never on a spinner or an error.
    const int cached = currentLocationIndex();
    if (cached >= 0 && m_selected != cached) {
        m_selected = cached;
        save();
    }
    m_locating = true;
    m_locationReading = false;
    m_locationNote = weatherlocation::locatingNote();
    emit changed();
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        startIpFallback(weatherlocation::Failure::Unavailable,
                        generation, false);
        return;
    }
    m_locationTimer.start();
    beginLocationSession(generation, false);
}

void WeatherBackend::beginLocationSession(int generation,
                                          bool freshClientRetry) {
    if (!m_clientPath.isEmpty()) {
        startLocationClient(generation, freshClientRetry);
        return;
    }
    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusMessage getClient = geoClueCall(
        QStringLiteral("/org/freedesktop/GeoClue2"),
        QStringLiteral("org.freedesktop.GeoClue2.Manager"),
        QStringLiteral("GetClient"));
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(getClient), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, generation,
             freshClientRetry](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        if (!m_locating || generation != m_locationGeneration) return;
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            geoClueFailed(weatherlocation::failureForDbusName(
                              reply.error().name()),
                          generation);
            return;
        }
        m_clientPath = reply.value().path();
        m_clientConfigured = false;
        startLocationClient(generation, freshClientRetry);
    });
}

void WeatherBackend::startLocationClient(int generation,
                                         bool freshClientRetry) {
    QDBusConnection bus = QDBusConnection::systemBus();
    const bool connected = bus.connect(
        QStringLiteral("org.freedesktop.GeoClue2"), m_clientPath,
        QStringLiteral("org.freedesktop.GeoClue2.Client"),
        QStringLiteral("LocationUpdated"), this,
        SLOT(onLocationUpdated(QDBusObjectPath,QDBusObjectPath)));
    if (!connected) {
        geoClueFailed(weatherlocation::Failure::Unavailable,
                      generation);
        return;
    }
    auto doStart = [this, generation, freshClientRetry]() {
        if (!m_locating || generation != m_locationGeneration) return;
        QDBusConnection bus = QDBusConnection::systemBus();
        auto* startWatcher = new QDBusPendingCallWatcher(
            bus.asyncCall(geoClueCall(
                m_clientPath,
                QStringLiteral("org.freedesktop.GeoClue2.Client"),
                QStringLiteral("Start"))), this);
        connect(startWatcher, &QDBusPendingCallWatcher::finished, this,
                [this, startWatcher, generation,
                 freshClientRetry](QDBusPendingCallWatcher* sw) {
            sw->deleteLater();
            if (!m_locating || generation != m_locationGeneration) return;
            QDBusPendingReply<> reply = *sw;
            if (reply.isError()) {
                QString name = reply.error().name();
                if (!freshClientRetry
                    && (name.contains(QStringLiteral("UnknownObject"))
                        || name.contains(QStringLiteral("NoReply")))) {
                    // The kept client died with a GeoClue2 restart:
                    // forget it and take a fresh one, once.
                    stopLocationClient();
                    m_clientPath.clear();
                    m_clientConfigured = false;
                    beginLocationSession(generation, true);
                    return;
                }
                geoClueFailed(weatherlocation::failureForDbusName(name),
                              generation);
                return;
            }
            // A cached fix may already sit in the Location property;
            // readLocation only accepts it when its Timestamp is
            // fresh. LocationUpdated covers fresh fixes either way.
            QDBusMessage get = geoClueCall(
                m_clientPath,
                QStringLiteral("org.freedesktop.DBus.Properties"),
                QStringLiteral("Get"));
            get << QStringLiteral("org.freedesktop.GeoClue2.Client")
                << QStringLiteral("Location");
            auto* getWatcher = new QDBusPendingCallWatcher(
                QDBusConnection::systemBus().asyncCall(get), this);
            connect(getWatcher, &QDBusPendingCallWatcher::finished, this,
                    [this, getWatcher, generation](
                        QDBusPendingCallWatcher* gw) {
                gw->deleteLater();
                if (!m_locating || m_locationReading
                    || generation != m_locationGeneration)
                    return;
                QDBusPendingReply<QDBusVariant> reply = *gw;
                if (reply.isError()) return; // wait for the signal
                QString path = reply.value().variant()
                                   .value<QDBusObjectPath>().path();
                if (!path.isEmpty() && path != QStringLiteral("/"))
                    readLocation(path, generation, true);
            });
        });
    };
    if (m_clientConfigured) {
        doStart();
        return;
    }
    // DesktopId must match the installed .desktop file so the
    // GeoClue2 agent can name (and authorise) this app.
    // AccuracyLevel 3 = neighbourhood: enough for weather, without
    // asking for an exact fix. Both sets are checked: a failed
    // DesktopId would otherwise surface later as a misleading
    // "not authorised".
    auto setProp = [this, generation](const QString& prop,
                                      const QVariant& v,
                                      std::function<void()> next) {
        QDBusMessage set = geoClueCall(
            m_clientPath,
            QStringLiteral("org.freedesktop.DBus.Properties"),
            QStringLiteral("Set"));
        set << QStringLiteral("org.freedesktop.GeoClue2.Client") << prop
            << QVariant::fromValue(QDBusVariant(v));
        auto* watcher = new QDBusPendingCallWatcher(
            QDBusConnection::systemBus().asyncCall(set), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, watcher, generation, next](
                    QDBusPendingCallWatcher* w) {
            w->deleteLater();
            if (!m_locating || generation != m_locationGeneration) return;
            QDBusPendingReply<> reply = *w;
            if (reply.isError()) {
                geoClueFailed(weatherlocation::failureForDbusName(
                                  reply.error().name()),
                              generation);
                return;
            }
            next();
        });
    };
    setProp(QStringLiteral("DesktopId"),
            QStringLiteral("org.glassos.Weather"),
            [this, setProp, doStart]() {
                setProp(QStringLiteral("RequestedAccuracyLevel"),
                        QVariant(uint(3)),
                        [this, doStart]() {
                            m_clientConfigured = true;
                            doStart();
                        });
            });
}

void WeatherBackend::onLocationUpdated(const QDBusObjectPath&,
                                       const QDBusObjectPath& newPath) {
    if (!m_locating || m_locationReading) return;
    QString path = newPath.path();
    if (path.isEmpty() || path == QStringLiteral("/")) return;
    readLocation(path, m_locationGeneration, false);
}

void WeatherBackend::readLocation(const QString& locationPath,
                                  int generation, bool fromCache) {
    m_locationReading = true;
    QDBusMessage getAll = geoClueCall(
        locationPath, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("GetAll"));
    getAll << QStringLiteral("org.freedesktop.GeoClue2.Location");
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::systemBus().asyncCall(getAll), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, generation, fromCache](
                QDBusPendingCallWatcher* w) {
        w->deleteLater();
        if (!m_locating || generation != m_locationGeneration) return;
        QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isError()) {
            if (fromCache) {
                // Stale cache entry vanished; the signal path is
                // still live, so keep waiting rather than fail.
                m_locationReading = false;
                return;
            }
            geoClueFailed(weatherlocation::Failure::Invalid,
                          generation);
            return;
        }
        QVariantMap props = reply.value();
        const bool haveLat = props.contains(QStringLiteral("Latitude"));
        const bool haveLon = props.contains(QStringLiteral("Longitude"));
        double lat = props.value(QStringLiteral("Latitude")).toDouble();
        double lon = props.value(QStringLiteral("Longitude")).toDouble();
        double accuracy = props.value(QStringLiteral("Accuracy")).toDouble();
        QString description =
            props.value(QStringLiteral("Description")).toString();
        // Missing Longitude must not become lon 0, and NaN must not
        // slip past the range checks (all NaN comparisons are false).
        if (!haveLat || !haveLon || !qIsFinite(lat) || !qIsFinite(lon)
            || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
            if (fromCache) { m_locationReading = false; return; }
            geoClueFailed(weatherlocation::Failure::Invalid,
                          generation);
            return;
        }
        // batch713: an absurd/infinite radius is unknown, not
        // a claim (and must never reach qRound below).
        accuracy = weatherlocation::saneAccuracyM(accuracy);
        // Timestamp is seconds since the epoch. A cached fix can be
        // hours old; presenting it as "current" would be a lie.
        const qint64 stamp =
            props.value(QStringLiteral("Timestamp")).toLongLong();
        const QDateTime fixTime = stamp > 0
            ? QDateTime::fromSecsSinceEpoch(stamp) : QDateTime();
        const qint64 ageSecs = fixTime.isValid()
            ? fixTime.secsTo(QDateTime::currentDateTime()) : -1;
        if (fromCache && (ageSecs < 0 || ageSecs > 300)) {
            // Not a fresh fix: keep waiting for LocationUpdated
            // (the 30 s timer still bounds the wait honestly).
            m_locationReading = false;
            return;
        }
        const bool fixStale = ageSecs > 300;
        stopLocationClient();
        ++m_locationGeneration; // session done; stale watchers die
        m_locating = false;
        m_locationReading = false;
        m_locationNote.clear();
        if (fixStale)
            m_locationNote = QStringLiteral(
                "Showing your last known location from %1. Tap "
                "Current Location to update it.")
                .arg(fixTime.toString(QStringLiteral("HH:mm")));
        else if (accuracy > 10000)
            m_locationNote = QStringLiteral(
                "Your location is approximate (within about %1 km), "
                "so the forecast may be for a nearby area.")
                .arg(qRound(accuracy / 1000.0));
        weatherlocation::Fix fix;
        fix.lat = lat;
        fix.lon = lon;
        fix.accuracyM = accuracy;
        fix.source = weatherlocation::Source::System;
        applyLocationFix(fix, description, fixTime, fixStale);
    });
}

void WeatherBackend::applyLocationFix(
    const weatherlocation::Fix& fix, const QString& description,
    const QDateTime& fixTime, bool fixStale) {
    // IP fixes arrive with their city and are labelled approximate;
    // system fixes start as "Current Location" and are named by the
    // reverse-geocode lookup below. Neither invents a name.
    const bool approximate =
        fix.source == weatherlocation::Source::IpApproximate;
    QString region = weatherlocation::regionLabel(
        fix.source, fix.accuracyM, fix.region, fix.country);
    const QString cleanDescription =
        weatherlocation::cleanPlaceName(description);
    if (!approximate && !cleanDescription.isEmpty())
        region += QStringLiteral(" · ") + cleanDescription;
    const QString name = fix.city.isEmpty()
        ? QStringLiteral("Current Location") : fix.city;
    // The fix's own time, not "now": an old fix must not look fresh.
    const QString fixStamp = (fixTime.isValid()
                                  ? fixTime
                                  : QDateTime::currentDateTime())
                                 .toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    const int idx0 = currentLocationIndex();
    int idx = idx0;
    if (idx >= 0) {
        QVariantMap p = m_places.at(idx).toMap();
        bool moved = qAbs(p.value(QStringLiteral("lat")).toDouble()
                          - fix.lat) > 0.05
            || qAbs(p.value(QStringLiteral("lon")).toDouble()
                    - fix.lon) > 0.05;
        p[QStringLiteral("lat")] = fix.lat;
        p[QStringLiteral("lon")] = fix.lon;
        p[QStringLiteral("name")] = name;
        p[QStringLiteral("region")] = region;
        p[QStringLiteral("locationAccuracy")] = fix.accuracyM;
        p[QStringLiteral("locationSource")] =
            weatherlocation::sourceTag(fix.source);
        p[QStringLiteral("locationStale")] = fixStale;
        p[QStringLiteral("locationUpdated")] = fixStamp;
        if (moved) {
            // Old forecast/alerts/AQI describe the old place.
            for (const char* key : {"alerts", "alertsNote",
                                    "alertsChecked", "aqi", "aqiEu",
                                    "pm25", "pm10", "pollenType",
                                    "pollenValue", "pollenCategory"})
                p.remove(QLatin1String(key));
            if (p.value(QStringLiteral("hasData")).toBool())
                p[QStringLiteral("stale")] = true;
        }
        m_places[idx] = p;
    } else {
        m_places << QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("region"), region},
            {QStringLiteral("lat"), fix.lat},
            {QStringLiteral("lon"), fix.lon},
            {QStringLiteral("hasData"), false},
            {QStringLiteral("stale"), false},
            {QStringLiteral("isCurrentLocation"), true},
            {QStringLiteral("locationAccuracy"), fix.accuracyM},
            {QStringLiteral("locationSource"),
             weatherlocation::sourceTag(fix.source)},
            {QStringLiteral("locationStale"), fixStale},
            {QStringLiteral("locationUpdated"), fixStamp}};
        idx = int(m_places.size()) - 1;
    }
    m_selected = idx;
    m_error.clear();
    save();
    emit changed();
    fetchForecast(idx);
    // IP fixes already carry their city; only a system fix needs
    // naming, and only it may be renamed by the lookup.
    if (!approximate) reverseGeocodeCurrent(fix.lat, fix.lon);
}

// Name a system fix (city/region) via BigDataCloud's keyless client
// reverse-geocode endpoint; failure simply keeps "Current Location"
// — no name is ever invented. Coordinates already go to Open-Meteo
// for the forecast itself.
void WeatherBackend::reverseGeocodeCurrent(double lat, double lon) {
    QUrl url(QStringLiteral(
        "https://api.bigdatacloud.net/data/reverse-geocode-client"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(lat, 'f', 5));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(lon, 'f', 5));
    q.addQueryItem(QStringLiteral("localityLanguage"),
                   QStringLiteral("en"));
    url.setQuery(q);
    QNetworkReply* reply = m_net.get(requestFor(url));
    weatherbody::guardReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, lat, lon] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) return;
        QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        // batch713: reverse-geocode names are network input
        // persisted as the place name/region; clean like the
        // IP-fix names (bounded, one line, no bidi spoof).
        QString city = weatherlocation::cleanPlaceName(
            root.value(QStringLiteral("city")).toString());
        if (city.isEmpty())
            city = weatherlocation::cleanPlaceName(
                root.value(QStringLiteral("locality")).toString());
        if (city.isEmpty()) return;
        QString sub = weatherlocation::cleanPlaceName(
            root.value(QStringLiteral("principalSubdivision"))
                .toString());
        QString country = weatherlocation::cleanPlaceName(
            root.value(QStringLiteral("countryName")).toString());
        for (int i = 0; i < m_places.size(); ++i) {
            QVariantMap p = m_places.at(i).toMap();
            if (!p.value(QStringLiteral("isCurrentLocation")).toBool())
                continue;
            // A newer approximate fix superseded this lookup; its
            // city/approximate label must not be overwritten.
            if (weatherlocation::sourceFromTag(
                    p.value(QStringLiteral("locationSource"))
                        .toString())
                == weatherlocation::Source::IpApproximate)
                return;
            if (qAbs(p.value(QStringLiteral("lat")).toDouble() - lat) > 0.1
                || qAbs(p.value(QStringLiteral("lon")).toDouble() - lon) > 0.1)
                return; // a newer fix superseded this name lookup
            QString region = QStringLiteral("Current Location");
            QStringList parts;
            if (!sub.isEmpty()) parts << sub;
            if (!country.isEmpty()) parts << country;
            if (!parts.isEmpty())
                region += QStringLiteral(" · ")
                    + parts.join(QStringLiteral(", "));
            p[QStringLiteral("name")] = city;
            p[QStringLiteral("region")] = region;
            m_places[i] = p;
            save();
            emit changed();
            return;
        }
    });
}

// ---- Official alerts (National Weather Service, US only) -------------
// Runs as the tail of the serialised fetch chain (forecast -> air
// quality -> NWS), then notifications, then the queue advances.
void WeatherBackend::fetchNwsAlerts(double lat, double lon) {
    int idx = findPlace(lat, lon);
    if (idx < 0) { finishFetch(); return; }
    if (!isUsCoords(lat, lon)) {
        QVariantMap p = m_places.at(idx).toMap();
        p[QStringLiteral("alertsNote")] = QStringLiteral(
            "No official alert feed is bundled for this region; any "
            "alerts above are derived from the Open-Meteo forecast.");
        p[QStringLiteral("alertsChecked")] =
            QDateTime::currentDateTimeUtc().toString(
                QStringLiteral("yyyy-MM-dd HH:mm 'UTC'"));
        m_places[idx] = p;
        save();
        emit changed();
        notifyNewAlerts(idx);
        finishFetch();
        return;
    }
    QUrl url(QStringLiteral("https://api.weather.gov/alerts/active"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("point"),
                   QString::number(lat, 'f', 4) + QLatin1Char(',')
                       + QString::number(lon, 'f', 4));
    url.setQuery(q);
    QNetworkRequest req = requestFor(url);
    req.setRawHeader("Accept", "application/geo+json");
    beginRequest();
    QNetworkReply* reply = m_net.get(req);
    weatherbody::guardReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, lat, lon] {
        reply->deleteLater();
        endRequest();
        int idx = findPlace(lat, lon);
        if (idx < 0) { finishFetch(); return; }
        QVariantMap p = m_places.at(idx).toMap();
        if (reply->error() != QNetworkReply::NoError) {
            // Keep any previous official alerts; say they may be old.
            p[QStringLiteral("alertsNote")] = QStringLiteral(
                "National Weather Service alerts couldn't be checked "
                "just now; showing derived Open-Meteo alerts and any "
                "last official alerts.");
            m_places[idx] = p;
            save();
            emit changed();
            notifyNewAlerts(idx);
            finishFetch();
            return;
        }
        QJsonArray features = QJsonDocument::fromJson(reply->readAll())
                                  .object()
                                  .value(QStringLiteral("features"))
                                  .toArray();
        QVariantList merged;
        for (const QJsonValue& v : features) {
            if (merged.size() >= 10) break;
            QJsonObject props = v.toObject()
                                    .value(QStringLiteral("properties"))
                                    .toObject();
            QString event = props.value(QStringLiteral("event")).toString();
            if (event.isEmpty()) continue;
            QString nwsSeverity =
                props.value(QStringLiteral("severity")).toString();
            QString severity = QStringLiteral("advisory");
            if (nwsSeverity == QStringLiteral("Extreme"))
                severity = QStringLiteral("extreme");
            else if (nwsSeverity == QStringLiteral("Severe"))
                severity = QStringLiteral("severe");
            else if (nwsSeverity == QStringLiteral("Moderate"))
                severity = QStringLiteral("warning");
            else if (nwsSeverity == QStringLiteral("Minor"))
                severity = QStringLiteral("watch");
            QString headline =
                props.value(QStringLiteral("headline")).toString();
            QString detail =
                props.value(QStringLiteral("description")).toString()
                    .trimmed();
            QString instruction =
                props.value(QStringLiteral("instruction")).toString()
                    .trimmed();
            if (!instruction.isEmpty())
                detail += QStringLiteral("\n\n") + instruction;
            if (detail.size() > 2000)
                detail = detail.left(2000) + QStringLiteral("…");
            QString onset = props.value(QStringLiteral("onset")).toString();
            if (onset.isEmpty())
                onset = props.value(QStringLiteral("effective")).toString();
            QString expires =
                props.value(QStringLiteral("expires")).toString();
            QString when = displayIso(onset);
            if (!expires.isEmpty())
                when += QStringLiteral(" – ") + displayIso(expires);
            QString sender =
                props.value(QStringLiteral("senderName")).toString();
            merged << makeAlert(
                QStringLiteral("nws:")
                    + props.value(QStringLiteral("id")).toString(),
                severity, event,
                headline.isEmpty() ? detail
                                   : headline + QStringLiteral("\n\n")
                                         + detail,
                when,
                QStringLiteral("National Weather Service")
                    + (sender.isEmpty()
                           ? QStringLiteral(" (api.weather.gov)")
                           : QStringLiteral(" · ") + sender)
                    + QStringLiteral(" · official"),
                true);
        }
        for (const QVariant& v :
             p.value(QStringLiteral("alerts")).toList())
            if (!v.toMap().value(QStringLiteral("official")).toBool())
                merged << v; // derived alerts stay, labelled derived
        sortAlerts(merged);
        p[QStringLiteral("alerts")] = merged;
        p[QStringLiteral("alertsNote")] = QStringLiteral(
            "Official alerts: National Weather Service (api.weather.gov), "
            "checked ")
            + QDateTime::currentDateTimeUtc().toString(
                  QStringLiteral("HH:mm 'UTC'"))
            + QStringLiteral(". Derived Open-Meteo alerts are labelled "
                             "as such.");
        p[QStringLiteral("alertsChecked")] =
            QDateTime::currentDateTimeUtc().toString(
                QStringLiteral("yyyy-MM-dd HH:mm 'UTC'"));
        m_places[idx] = p;
        save();
        emit changed();
        notifyNewAlerts(idx);
        finishFetch();
    });
}

// ---- Notifications (org.freedesktop.Notifications) -------------------
// Severe/extreme alerts (and official Warnings) notify once per alert
// id; ids persist in places.json, so refreshes/restarts stay quiet.
void WeatherBackend::notifyNewAlerts(int index) {
    if (index < 0 || index >= m_places.size()) return;
    QVariantMap p = m_places.at(index).toMap();
    if (p.value(QStringLiteral("stale")).toBool()) return; // old data
    for (const QVariant& v : p.value(QStringLiteral("alerts")).toList()) {
        QVariantMap alert = v.toMap();
        QString id = alert.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || m_notifiedAlerts.contains(id)
                || m_pendingAlerts.contains(id)) continue;
        int rank = severityRank(
            alert.value(QStringLiteral("severity")).toString());
        bool officialWarning =
            alert.value(QStringLiteral("official")).toBool()
            && alert.value(QStringLiteral("title")).toString()
                   .contains(QStringLiteral("Warning"));
        if (rank < 3 && !officialWarning) continue;
        // Pending mark prevents duplicates while the call is in
        // flight; it is never persisted (see backend.h).
        m_pendingAlerts.insert(id);
        sendNotification(alert, weatherplaces::displayName(p));
    }
}

void WeatherBackend::sendNotification(const QVariantMap& alert,
                                      const QString& placeName) {
    const QString id = alert.value(QStringLiteral("id")).toString();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "Weather: notification not delivered (no session "
                      "bus) for alert" << id;
        m_pendingAlerts.remove(id);
        return;
    }
    QString body = placeName + QStringLiteral(" — ")
        + alert.value(QStringLiteral("detail")).toString()
              .section(QLatin1Char('\n'), 0, 0);
    if (body.size() > 240) body = body.left(240) + QStringLiteral("…");
    body += QStringLiteral("\n") + alert.value(QStringLiteral("source"))
                                        .toString();
    QVariantMap hints;
    hints[QStringLiteral("urgency")] = QVariant::fromValue<uchar>(
        severityRank(alert.value(QStringLiteral("severity")).toString()) >= 3
            ? 2 : 1);
    hints[QStringLiteral("desktop-entry")] =
        QStringLiteral("org.glassos.Weather");
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("Notify"));
    msg << QStringLiteral("Weather") << uint(0)
        << QStringLiteral("org.glassos.Weather")
        << alert.value(QStringLiteral("title")).toString() << body
        << QStringList{} << hints << int(-1); // server default expiry
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, id](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        QDBusPendingReply<uint> reply = *w;
        if (reply.isError()) {
            qWarning() << "Weather: notification not delivered:"
                       << reply.error().name() << reply.error().message();
            m_pendingAlerts.remove(id); // retry on a later refresh
        } else {
            m_pendingAlerts.remove(id);
            m_notifiedAlerts[id] = QDateTime::currentSecsSinceEpoch();
            save(); // persist the notified id
        }
    });
}

// ---- Air Quality Map (OpenStreetMap tiles) -------------------------
// Only the tiles the current viewport needs are requested (never
// bulk/pre-fetch), at most four at a time, with an identifying
// User-Agent, and cached on disk — the OSM tile usage policy. A
// cached tile is reused for 30 days; an expired one stays on screen
// while its replacement is fetched, and a failed refresh of an
// expired tile is not an error. A missing tile that fails leaves a
// blank gap plus mapNote, never a substitute/fake map.
namespace {
constexpr qint64 kMapTileMaxAgeSecs = 30LL * 24 * 3600;
constexpr qint64 kMapCacheCapBytes = 64LL * 1024 * 1024;
constexpr int kMapMaxInFlight = 4;
bool cachedTileUsable(const QString& path, bool* expired) {
    QFileInfo info(path);
    if (!info.isFile() || info.size() <= 0) return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    // Signature + IHDR only; the full PNG is decoded by QML's Image.
    if (info.size() < 24 || !weathermap::isPng(f.read(24)))
        return false;
    if (expired)
        *expired = info.lastModified().secsTo(QDateTime::currentDateTime())
                   > kMapTileMaxAgeSecs;
    return true;
}
} // namespace

QString WeatherBackend::mapCacheDir() const {
    QString dir = QStandardPaths::writableLocation(
                      QStandardPaths::CacheLocation)
                  + QStringLiteral("/map-tiles");
    QDir().mkpath(dir);
    return dir;
}

void WeatherBackend::pruneMapCache() const {
    QDir dir(mapCacheDir());
    QFileInfoList files = dir.entryInfoList(
        QStringList{QStringLiteral("*.png")}, QDir::Files,
        QDir::Time | QDir::Reversed); // oldest first
    // Tiles live in z/x/ subfolders, so walk those too.
    for (const QFileInfo& sub : dir.entryInfoList(
             QDir::Dirs | QDir::NoDotAndDotDot))
        for (const QFileInfo& sub2 : QDir(sub.absoluteFilePath())
                 .entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            files += QDir(sub2.absoluteFilePath()).entryInfoList(
                QStringList{QStringLiteral("*.png")}, QDir::Files);
    std::sort(files.begin(), files.end(),
              [](const QFileInfo& a, const QFileInfo& b) {
                  return a.lastModified() < b.lastModified();
              });
    qint64 total = 0;
    for (const QFileInfo& f : files) total += f.size();
    for (const QFileInfo& f : files) {
        if (total <= kMapCacheCapBytes) break;
        total -= f.size();
        QFile::remove(f.absoluteFilePath());
    }
}

void WeatherBackend::setMapZoom(int v) {
    v = weathermap::clampZoom(v);
    if (m_mapZoom == v) return;
    m_mapZoom = v;
    save();
    if (m_mapViewSet) refreshMapTiles();
    emit changed();
}

void WeatherBackend::setMapView(double lat, double lon,
                                int width, int height) {
    // The panel is a few hundred pixels; clamp so a stray huge
    // viewport can never turn into a bulk tile download.
    width = qBound(1, width, 1024);
    height = qBound(1, height, 512);
    if (m_mapViewSet && qAbs(lat - m_mapLat) < 1e-9
        && qAbs(lon - m_mapLon) < 1e-9
        && width == m_mapWidth && height == m_mapHeight)
        return; // same view: tiles already laid out/fetching
    const bool centreMoved = !m_mapViewSet
        || qAbs(lat - m_mapLat) > 1e-6 || qAbs(lon - m_mapLon) > 1e-6;
    m_mapViewSet = true;
    m_mapLat = lat;
    m_mapLon = lon;
    m_mapWidth = width;
    m_mapHeight = height;
    // A new place gets a fresh chance at tiles that failed before
    // (e.g. the network came back); a mere resize does not retry.
    if (centreMoved) m_mapFailed.clear();
    refreshMapTiles();
    emit changed();
}

void WeatherBackend::retryMap() {
    if (!m_mapViewSet) return;
    m_mapFailed.clear();
    refreshMapTiles();
    emit changed();
}

void WeatherBackend::refreshMapTiles() {
    const QVector<weathermap::Tile> tiles = weathermap::tilesFor(
        m_mapLat, m_mapLon, m_mapZoom, m_mapWidth, m_mapHeight);
    QVariantList laidOut;
    int missing = 0, failed = 0;
    for (const weathermap::Tile& t : tiles) {
        const QString key = weathermap::tileCachePath(t.z, t.x, t.y);
        const QString path = mapCacheDir() + QLatin1Char('/') + key;
        bool expired = false;
        const bool usable = cachedTileUsable(path, &expired);
        if (!usable || expired) {
            if (!m_mapFailed.contains(key)
                && !m_mapInFlight.contains(key)
                && !m_mapQueue.contains(key))
                m_mapQueue << key;
        }
        if (!usable) {
            ++missing;
            if (m_mapFailed.contains(key)) ++failed;
        }
        laidOut << QVariantMap{
            {QStringLiteral("source"),
             usable ? QUrl::fromLocalFile(path).toString() : QString()},
            {QStringLiteral("left"), t.left},
            {QStringLiteral("top"), t.top},
            {QStringLiteral("ready"), usable}};
    }
    m_mapTiles = laidOut;
    if (tiles.isEmpty())
        m_mapNote = QStringLiteral(
            "No map for these coordinates.");
    else if (failed > 0 && failed == missing)
        m_mapNote = QStringLiteral(
            "Map tiles couldn't be loaded — you may be offline. "
            "The coordinates above are still exact.");
    else if (failed > 0)
        m_mapNote = QStringLiteral(
            "Some map tiles couldn't be loaded — you may be offline.");
    else
        m_mapNote.clear();
    processMapQueue();
}

void WeatherBackend::processMapQueue() {
    while (m_mapInFlight.size() < kMapMaxInFlight
           && !m_mapQueue.isEmpty()) {
        const QString key = m_mapQueue.takeFirst();
        const QStringList parts = key.split(QLatin1Char('/'));
        if (parts.size() != 3) continue;
        const QString url = weathermap::tileUrl(
            parts.at(0).toInt(), parts.at(1).toInt(),
            parts.at(2).chopped(4).toInt()); // strip ".png"
        if (url.isEmpty()) continue;
        m_mapInFlight.insert(key);
        QNetworkRequest req{QUrl(url)};
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral(
            "VisionOS-Weather/0.1 (org.glassos.Weather; "
            "OpenStreetMap tile client)"));
        req.setTransferTimeout(15000);
        QNetworkReply* reply = m_net.get(req);
        weatherbody::guardReply(reply, weatherbody::kMaxTileBytes);
        connect(reply, &QNetworkReply::finished, this,
                [this, reply, key] {
            reply->deleteLater();
            m_mapInFlight.remove(key);
            const int status = reply->attribute(
                QNetworkRequest::HttpStatusCodeAttribute).toInt();
            // Error first (batch119): an aborted oversized tile
            // has no readable body; never readAll() it.
            const QByteArray body =
                reply->error() == QNetworkReply::NoError
                    ? reply->readAll() : QByteArray();
            bool stored = false;
            if (reply->error() == QNetworkReply::NoError
                && status == 200 && body.size() > 0
                && body.size() <= weatherbody::kMaxTileBytes
                && weathermap::isPng(body)) {
                const QString path =
                    mapCacheDir() + QLatin1Char('/') + key;
                QDir().mkpath(QFileInfo(path).absolutePath());
                QSaveFile f(path);
                if (f.open(QIODevice::WriteOnly)
                    && f.write(body) == body.size())
                    stored = f.commit();
            }
            if (!stored)
                // Marked failed either way so refreshMapTiles does
                // not immediately re-queue it (an expired tile would
                // otherwise refetch in a loop). An expired-but-usable
                // tile stays on screen and raises no note — only
                // missing tiles count towards mapNote. Retry or a
                // place change clears the mark.
                m_mapFailed.insert(key);
            if (m_mapViewSet) refreshMapTiles();
            emit changed();
        });
    }
}
