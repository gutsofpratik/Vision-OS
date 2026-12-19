#include "summary.h"
#include "derived.h"
#include "placeorder.h"
#include <cmath>
#include <QStringList>
#include <QVariantList>

namespace weathersummary {
namespace {

// A numeric field counts as present only when the key exists, holds
// a valid number, and is not NaN/inf (a restored JSON snapshot can
// carry nulls where the API omitted a value).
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
QString str(const QVariantMap& m, const char* key) {
    return m.value(QString::fromLatin1(key)).toString().trimmed();
}

// Same rounding/conversion as the QML temp() helper and the
// backend's formatWind/formatPressure (src/units.*), so the copied
// text always matches what is on screen.
QString temp(double celsius, bool fahrenheit) {
    double v = fahrenheit ? celsius * 9.0 / 5.0 + 32.0 : celsius;
    return QString::number(qRound(v))
        + (fahrenheit ? QStringLiteral("°F") : QStringLiteral("°C"));
}
QString severityWord(const QString& severity) {
    if (severity == QStringLiteral("extreme"))
        return QStringLiteral("Extreme");
    if (severity == QStringLiteral("severe"))
        return QStringLiteral("Severe");
    if (severity == QStringLiteral("warning"))
        return QStringLiteral("Warning");
    if (severity == QStringLiteral("watch"))
        return QStringLiteral("Watch");
    return QStringLiteral("Advisory");
}

} // namespace

QString summaryText(const QVariantMap& place, bool fahrenheit) {
    return summaryText(place, fahrenheit,
                       weatherunits::defaultWindUnit(fahrenheit),
                       weatherunits::PressureUnit::Hpa,
                       weatherunits::PrecipUnit::Mm,
                       weatherunits::DistanceUnit::Km);
}

QString summaryText(const QVariantMap& place, bool fahrenheit,
                    weatherunits::WindUnit windUnit,
                    weatherunits::PressureUnit pressureUnit,
                    weatherunits::PrecipUnit precipUnit,
                    weatherunits::DistanceUnit distanceUnit,
                    qint64 nowEpoch) {
    if (!place.value(QStringLiteral("hasData")).toBool()
        || !hasNum(place, "temp"))
        return QString();

    QStringList lines;

    // Title: nickname first, geocoded name + region kept beside it
    // (mirrors the hero subtitle) so a shared summary stays clear.
    QString title = weatherplaces::displayName(place);
    QString name = str(place, "name");
    QString region = str(place, "region");
    QStringList where;
    if (!name.isEmpty() && name != title) where << name;
    if (!region.isEmpty()) where << region;
    if (!where.isEmpty())
        title += QStringLiteral(" (") + where.join(QStringLiteral(", "))
            + QLatin1Char(')');
    if (place.value(QStringLiteral("isCurrentLocation")).toBool())
        title += QStringLiteral(" · current location");
    lines << title;

    // Now: condition, temperature, feels-like, today's range.
    QString now;
    QString condition = str(place, "condition");
    if (!condition.isEmpty()) now += condition + QStringLiteral(", ");
    now += temp(num(place, "temp"), fahrenheit);
    if (hasNum(place, "feels"))
        now += QStringLiteral(" (feels like ")
            + temp(num(place, "feels"), fahrenheit) + QLatin1Char(')');
    if (hasNum(place, "hi") && hasNum(place, "lo"))
        now += QStringLiteral(" · H ") + temp(num(place, "hi"), fahrenheit)
            + QStringLiteral(" / L ") + temp(num(place, "lo"), fahrenheit);
    lines << now;

    // Detail line: only fields the API actually reported.
    QStringList detail;
    if (hasNum(place, "wind") && num(place, "wind") >= 0) {
        QString w = QStringLiteral("Wind ")
            + weatherunits::formatWind(num(place, "wind"), windUnit);
        QString compass = str(place, "windCompass");
        if (!compass.isEmpty()) w += QStringLiteral(" from ") + compass;
        if (hasNum(place, "gusts") && num(place, "gusts") >= 0)
            w += QStringLiteral(", gusts ")
                + weatherunits::formatWind(num(place, "gusts"),
                                           windUnit);
        QString beaufort = str(place, "beaufortLabel");
        if (!beaufort.isEmpty() && hasNum(place, "beaufort"))
            w += QStringLiteral(" (Beaufort ")
                + QString::number(qRound(num(place, "beaufort")))
                + QStringLiteral(", ") + beaufort.toLower()
                + QLatin1Char(')');
        detail << w;
    }
    if (hasNum(place, "heatIndex"))
        detail << QStringLiteral("Heat index ")
            + temp(num(place, "heatIndex"), fahrenheit);
    if (hasNum(place, "windChill"))
        detail << QStringLiteral("Wind chill ")
            + temp(num(place, "windChill"), fahrenheit);
    if (hasNum(place, "wetBulb"))
        detail << QStringLiteral("Wet-bulb ")
            + temp(num(place, "wetBulb"), fahrenheit);
    if (hasNum(place, "humidex")) {
        QString h = QStringLiteral("Humidex ")
            + QString::number(qRound(num(place, "humidex")));
        QString cat = str(place, "humidexCategory");
        if (!cat.isEmpty())
            h += QStringLiteral(" (") + cat.toLower() + QLatin1Char(')');
        detail << h;
    }
    if (hasNum(place, "frostPoint"))
        detail << QStringLiteral("Frost point ")
            + temp(num(place, "frostPoint"), fahrenheit);
    if (hasNum(place, "vpdKpa"))
        detail << QStringLiteral("Vapour-pressure deficit ")
            + QString::number(num(place, "vpdKpa"), 'f', 2)
            + QStringLiteral(" kPa");
    if (hasNum(place, "diurnalRange"))
        detail << QStringLiteral("Day–night swing ")
            + weatherderived::formatTempDelta(
                  num(place, "diurnalRange"), fahrenheit)
                  .remove(QLatin1Char('+'));
    if (hasNum(place, "pressure") && num(place, "pressure") > 0) {
        QString pr = QStringLiteral("Pressure ")
            + weatherunits::formatPressure(num(place, "pressure"),
                                           pressureUnit);
        QString trend = str(place, "pressureTrendWord");
        if (!trend.isEmpty())
            pr += QStringLiteral(" (") + trend.toLower()
                + QStringLiteral(", 3 h)");
        detail << pr;
    }
    if (hasNum(place, "humidity"))
        detail << QStringLiteral("Humidity ")
            + QString::number(qRound(num(place, "humidity")))
            + QLatin1Char('%');
    if (hasNum(place, "precip") && num(place, "precip") >= 0)
        detail << QStringLiteral("Precipitation ")
            + weatherunits::formatPrecip(num(place, "precip"),
                                         precipUnit)
            + QStringLiteral(" last hour");
    if (hasNum(place, "visibility") && num(place, "visibility") >= 0)
        detail << QStringLiteral("Visibility ")
            + weatherunits::formatVisibility(
                  num(place, "visibility"), distanceUnit);
    if (hasNum(place, "uvMax")) {
        QString uv = QStringLiteral("UV max ")
            + QString::number(num(place, "uvMax"), 'f', 1);
        QString cat = weatherderived::uvCategory(num(place, "uvMax"));
        if (!cat.isEmpty()) uv += QStringLiteral(" (") + cat + QLatin1Char(')');
        detail << uv;
    }
    if (hasNum(place, "aqi")) {
        QString aqi = QStringLiteral("US AQI ")
            + QString::number(qRound(num(place, "aqi")));
        QString cat = weatherderived::aqiCategory(num(place, "aqi"));
        if (!cat.isEmpty()) aqi += QStringLiteral(" (") + cat + QLatin1Char(')');
        detail << aqi;
    }
    if (hasNum(place, "aqiEu")) {
        QString eu = QStringLiteral("European AQI ")
            + QString::number(qRound(num(place, "aqiEu")));
        QString cat = str(place, "europeanAqiCategory");
        if (!cat.isEmpty())
            eu += QStringLiteral(" (") + cat + QLatin1Char(')');
        detail << eu;
    }
    {
        QString dom = str(place, "dominantPollutant");
        if (!dom.isEmpty() && hasNum(place, "dominantPollutantValue")) {
            QString line = QStringLiteral("Main pollutant ") + dom
                + QStringLiteral(" ")
                + QString::number(
                      num(place, "dominantPollutantValue"), 'f', 0)
                + QStringLiteral(" µg/m³");
            if (hasNum(place, "dominantPollutantRatio"))
                line += QStringLiteral(" (")
                    + QString::number(
                          num(place, "dominantPollutantRatio"), 'f', 1)
                    + QStringLiteral("× WHO guideline, derived)");
            detail << line;
        }
    }
    QString sunrise = str(place, "sunrise");
    QString sunset = str(place, "sunset");
    if (!sunrise.isEmpty() && !sunset.isEmpty()) {
        QString sun = QStringLiteral("Sunrise ") + sunrise
            + QStringLiteral(", sunset ") + sunset
            + QStringLiteral(" (place local)");
        if (hasNum(place, "daylightMinutes"))
            sun += QStringLiteral(", daylight ")
                + weatherderived::formatDurationMinutes(
                      qRound(num(place, "daylightMinutes")));
        QString noon = str(place, "solarNoon");
        if (!noon.isEmpty())
            sun += QStringLiteral(", solar noon ") + noon;
        detail << sun;
    }
    if (!detail.isEmpty())
        lines << detail.join(QStringLiteral(" · "));

    // Next hours (the strip's first entries), precipitation chance
    // only when reported and non-zero, as in the UI.
    QVariantList hourly = place.value(QStringLiteral("hourly")).toList();
    QStringList hours;
    for (int i = 0; i < hourly.size() && hours.size() < 6; ++i) {
        QVariantMap h = hourly.at(i).toMap();
        QString label = str(h, "label");
        if (label.isEmpty() || !hasNum(h, "temp")) continue;
        QString entry = label + QLatin1Char(' ')
            + temp(num(h, "temp"), fahrenheit);
        if (hasNum(h, "precipProb") && num(h, "precipProb") > 0)
            entry += QLatin1Char(' ')
                + QString::number(qRound(num(h, "precipProb")))
                + QStringLiteral("% precip");
        hours << entry;
    }
    if (!hours.isEmpty())
        lines << QStringLiteral("Next hours: ")
            + hours.join(QStringLiteral(" · "));

    // Tomorrow, when the daily forecast has a second day.
    QVariantList daily = place.value(QStringLiteral("daily")).toList();
    if (daily.size() > 1) {
        QVariantMap d = daily.at(1).toMap();
        QStringList bits;
        QString day = str(d, "day");
        bits << (day.isEmpty() ? QStringLiteral("Tomorrow")
                               : QStringLiteral("Tomorrow (") + day
                                     + QLatin1Char(')'));
        QString dCondition = str(d, "condition");
        if (!dCondition.isEmpty()) bits << dCondition;
        if (hasNum(d, "hi") && hasNum(d, "lo"))
            bits << QStringLiteral("H ")
                + temp(num(d, "hi"), fahrenheit)
                + QStringLiteral(" / L ")
                + temp(num(d, "lo"), fahrenheit);
        if (hasNum(d, "precipProb") && num(d, "precipProb") > 0)
            bits << QString::number(qRound(num(d, "precipProb")))
                + QStringLiteral("% precip");
        if (hasNum(place, "tomorrowHiDelta"))
            bits << QStringLiteral("high ")
                + weatherderived::formatTempDelta(
                      num(place, "tomorrowHiDelta"), fahrenheit)
                + QStringLiteral(" vs today");
        if (hasNum(d, "sunshineHours"))
            bits << QString::number(num(d, "sunshineHours"), 'f', 1)
                + QStringLiteral(" h sunshine expected");
        if (hasNum(d, "snowSum") && num(d, "snowSum") > 0)
            bits << weatherunits::formatSnow(num(d, "snowSum"),
                                             precipUnit)
                + QStringLiteral(" snow expected");
        if (bits.size() > 1)
            lines << bits.join(QStringLiteral(" · "));
    }

    // Next-24 h precipitation outlook (derived at fetch time;
    // absent fields stay absent).
    {
        QStringList bits;
        if (hasNum(place, "precipNext24Mm"))
            bits << weatherunits::formatPrecip(
                        num(place, "precipNext24Mm"), precipUnit)
                    + QStringLiteral(" expected in 24 h");
        if (hasNum(place, "precipPeakProb")
            && num(place, "precipPeakProb") > 0) {
            QString peak = QStringLiteral("peak chance ")
                + QString::number(qRound(num(place, "precipPeakProb")))
                + QLatin1Char('%');
            QString peakLabel = str(place, "precipPeakLabel");
            if (!peakLabel.isEmpty())
                peak += QStringLiteral(" at ") + peakLabel;
            bits << peak;
        }
        QString firstLikely = str(place, "precipFirstLikely");
        if (!firstLikely.isEmpty())
            bits << QStringLiteral("likely from ") + firstLikely;
        QString domType = str(place, "precipDominantType");
        if (!domType.isEmpty())
            bits << QStringLiteral("mostly ") + domType.toLower();
        if (hasNum(place, "snowNext24Cm")
            && num(place, "snowNext24Cm") > 0)
            bits << weatherunits::formatSnow(
                        num(place, "snowNext24Cm"), precipUnit)
                + QStringLiteral(" snow in 24 h");
        if (!bits.isEmpty())
            lines << QStringLiteral("Precipitation: ")
                + bits.join(QStringLiteral(" · "));
    }

    // Sky + outlook lines (computed astronomy / derived outlooks,
    // present only when stamped; labelled as such).
    {
        QStringList bits;
        QString polar = str(place, "polarState");
        if (polar == QStringLiteral("polar-day"))
            bits << QStringLiteral("Polar day (sun stays up)");
        else if (polar == QStringLiteral("polar-night"))
            bits << QStringLiteral("Polar night (sun stays down)");
        QString civilDawn = str(place, "civilDawn");
        QString civilDusk = str(place, "civilDusk");
        if (!civilDawn.isEmpty() && !civilDusk.isEmpty())
            bits << QStringLiteral("civil twilight ") + civilDawn
                + QStringLiteral("–") + civilDusk;
        QString nightKind = str(place, "nightKind");
        if (!nightKind.isEmpty()) bits << nightKind.toLower();
        QString golden = str(place, "goldenEvening");
        if (!golden.isEmpty())
            bits << QStringLiteral("golden hour ") + golden;
        QString nauticalDawn = str(place, "nauticalDawn");
        QString nauticalDusk = str(place, "nauticalDusk");
        if (!nauticalDawn.isEmpty() && !nauticalDusk.isEmpty())
            bits << QStringLiteral("nautical twilight ")
                + nauticalDawn + QStringLiteral("–") + nauticalDusk;
        QString blueMorning = str(place, "blueMorning");
        if (!blueMorning.isEmpty())
            bits << QStringLiteral("blue hour ") + blueMorning;
        if (hasNum(place, "sunshineFraction"))
            bits << QString::number(
                        qRound(num(place, "sunshineFraction") * 100))
                + QStringLiteral("% of daylight sunny (forecast)");
        if (!bits.isEmpty())
            lines << QStringLiteral("Sky (computed, approx): ")
                + bits.join(QStringLiteral(" · "));
    }
    {
        QStringList bits;
        QString moonName = str(place, "moonName");
        if (!moonName.isEmpty()) {
            QString moon = moonName;
            if (hasNum(place, "moonIllum"))
                moon += QStringLiteral(", ")
                    + QString::number(qRound(num(place, "moonIllum")))
                    + QStringLiteral("% illuminated");
            bits << moon;
        }
        QString moonrise = str(place, "moonrise");
        QString moonset = str(place, "moonset");
        if (!moonrise.isEmpty())
            bits << QStringLiteral("moonrise ") + moonrise;
        if (!moonset.isEmpty())
            bits << QStringLiteral("moonset ") + moonset;
        QString moonNote = str(place, "moonNote");
        if (!moonNote.isEmpty()) bits << moonNote.toLower();
        if (hasNum(place, "moonDistanceKm"))
            bits << QString::number(
                        qRound(num(place, "moonDistanceKm") / 1000.0)
                        * 1000)
                + QStringLiteral(" km away (approx)");
        QString nextFull = str(place, "nextFullMoon");
        if (!nextFull.isEmpty())
            bits << QStringLiteral("next full moon ~") + nextFull;
        QString nextNew = str(place, "nextNewMoon");
        if (!nextNew.isEmpty())
            bits << QStringLiteral("next new moon ~") + nextNew;
        if (!bits.isEmpty())
            lines << QStringLiteral("Moon (computed, approx): ")
                + bits.join(QStringLiteral(" · "));
    }
    {
        QStringList bits;
        QString protectFrom = str(place, "uvProtectFrom");
        QString protectUntil = str(place, "uvProtectUntil");
        if (!protectFrom.isEmpty() && !protectUntil.isEmpty())
            bits << QStringLiteral("sun protection ") + protectFrom
                + QStringLiteral("–") + protectUntil
                + QStringLiteral(" (UV 3+)");
        QString frost = str(place, "frostRisk");
        if (!frost.isEmpty())
            bits << frost.toLower()
                + QStringLiteral(" (derived, not official)");
        QString fog = str(place, "fogRisk");
        if (!fog.isEmpty() && fog != QStringLiteral("Low fog risk"))
            bits << fog.toLower()
                + QStringLiteral(" (derived, not official)");
        QString pollenType = str(place, "pollenType");
        if (!pollenType.isEmpty() && hasNum(place, "pollenValue")) {
            QString pollen = pollenType + QStringLiteral(" pollen ")
                + QString::number(qRound(num(place, "pollenValue")))
                + QStringLiteral(" grains/m³");
            QString cat = str(place, "pollenCategory");
            if (!cat.isEmpty())
                pollen += QStringLiteral(" (") + cat + QLatin1Char(')');
            bits << pollen;
        }
        {
            QString peakType = str(place, "pollenPeakType");
            if (!peakType.isEmpty()
                && hasNum(place, "pollenPeakValue")) {
                QString peak = peakType
                    + QStringLiteral(" pollen peaks at ")
                    + QString::number(
                          qRound(num(place, "pollenPeakValue")))
                    + QStringLiteral(" grains/m³");
                QString label = str(place, "pollenPeakLabel");
                if (!label.isEmpty())
                    peak += QStringLiteral(" around ") + label;
                bits << peak;
            }
        }
        QString trend = str(place, "tempTrendWord");
        if (!trend.isEmpty() && hasNum(place, "tempDelta6h"))
            bits << trend.toLower() + QStringLiteral(" (")
                + weatherderived::formatTempDelta(
                      num(place, "tempDelta6h"), fahrenheit)
                + QStringLiteral(" in 6 h)");
        QString windowFrom = str(place, "bestWindowFrom");
        QString windowUntil = str(place, "bestWindowUntil");
        if (!windowFrom.isEmpty() && !windowUntil.isEmpty()) {
            QString w = QStringLiteral("best outdoor window ")
                + windowFrom + QStringLiteral("–") + windowUntil;
            QString word = str(place, "bestWindowWord");
            if (!word.isEmpty())
                w += QStringLiteral(" (") + word.toLower()
                    + QStringLiteral(", derived)");
            bits << w;
        }
        QString clothing = str(place, "clothingAdvice");
        if (!clothing.isEmpty())
            bits << QStringLiteral("wear: ") + clothing.toLower()
                + QStringLiteral(" (derived)");
        if (hasNum(place, "capePeak")
            && num(place, "capePeak") >= 1000.0) {
            QString cape = QStringLiteral("CAPE peaks at ")
                + QString::number(qRound(num(place, "capePeak")))
                + QStringLiteral(" J/kg");
            QString cat = str(place, "capeCategory");
            if (!cat.isEmpty())
                cape += QStringLiteral(" (") + cat.toLower()
                    + QLatin1Char(')');
            bits << cape;
        }
        QString freezing = str(place, "freezingWord");
        if (!freezing.isEmpty()
            && freezing.contains(QStringLiteral("at/below")))
            bits << freezing.toLower();
        if (hasNum(place, "radiationPeak")
            && num(place, "radiationPeak") > 0)
            bits << QStringLiteral("solar radiation peaks at ")
                + QString::number(qRound(num(place, "radiationPeak")))
                + QStringLiteral(" W/m²");
        QString cloudLayer = str(place, "cloudLayerWord");
        if (!cloudLayer.isEmpty()) bits << cloudLayer.toLower();
        if (!bits.isEmpty())
            lines << QStringLiteral("Outlook: ")
                + bits.join(QStringLiteral(" · "));
    }

    // Alerts keep severity, timing and official/derived labelling.
    QVariantList alerts = place.value(QStringLiteral("alerts")).toList();
    bool anyOfficial = false;
    for (const QVariant& v : alerts) {
        QVariantMap a = v.toMap();
        QString alertTitle = str(a, "title");
        if (alertTitle.isEmpty()) continue;
        bool official = a.value(QStringLiteral("official")).toBool();
        anyOfficial = anyOfficial || official;
        QString line = QStringLiteral("Alert (")
            + severityWord(str(a, "severity")) + QStringLiteral(", ")
            + (official ? QStringLiteral("official")
                        : QStringLiteral("derived, not official"))
            + QStringLiteral("): ") + alertTitle;
        QString when = str(a, "when");
        if (!when.isEmpty()) line += QStringLiteral(" · ") + when;
        lines << line;
    }

    // Provenance + freshness: stale data is never passed off as live.
    QString updated = str(place, "updated");
    QString footer = place.value(QStringLiteral("stale")).toBool()
        ? QStringLiteral("Stale — last fetched")
        : QStringLiteral("Updated");
    if (!updated.isEmpty()) footer += QLatin1Char(' ') + updated;
    if (nowEpoch > 0 && hasNum(place, "fetchedAt")) {
        QString age = weatherderived::cacheAgeLabel(
            qint64(num(place, "fetchedAt")), nowEpoch);
        if (!age.isEmpty())
            footer += QStringLiteral(" (fetched ") + age
                + QLatin1Char(')');
    }
    footer += QStringLiteral(" · Source: Open-Meteo");
    if (anyOfficial)
        footer += QStringLiteral(
            "; official alerts: National Weather Service");
    lines << footer;

    return lines.join(QLatin1Char('\n'));
}

} // namespace weathersummary
