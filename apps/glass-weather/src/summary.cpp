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
// Backend batch1028: finite is not the same as possible. A
// restored snapshot field of 1e30 reached summary's own qRound
// formatting and printed "-2147483648°C" / "-2147483648%"
// (the units formatters already reject these, batch448, but
// temp/percent/count lines here did not). Every number the
// summary formats itself is therefore range-checked against a
// generous physical bound; an impossible optional field is
// omitted like an unreported one, never printed as a fact.
bool hasNumIn(const QVariantMap& m, const char* key, double lo,
              double hi) {
    if (!hasNum(m, key)) return false;
    const double d = m.value(QString::fromLatin1(key)).toDouble();
    return d >= lo && d <= hi;
}
bool hasTemp(const QVariantMap& m, const char* key) {
    // Far past any recorded surface extreme or heat index.
    return hasNumIn(m, key, -150.0, 150.0);
}
bool hasPct(const QVariantMap& m, const char* key) {
    return hasNumIn(m, key, 0.0, 100.0);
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
        || !hasTemp(place, "temp"))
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
    if (hasTemp(place, "feels"))
        now += QStringLiteral(" (feels like ")
            + temp(num(place, "feels"), fahrenheit) + QLatin1Char(')');
    if (hasTemp(place, "hi") && hasTemp(place, "lo"))
        now += QStringLiteral(" · H ") + temp(num(place, "hi"), fahrenheit)
            + QStringLiteral(" / L ") + temp(num(place, "lo"), fahrenheit);
    lines << now;

    // Detail line: only fields the API actually reported.
    QStringList detail;
    if (hasNumIn(place, "wind", 0, 2000)) {
        QString w = QStringLiteral("Wind ")
            + weatherunits::formatWind(num(place, "wind"), windUnit);
        QString compass = str(place, "windCompass");
        if (!compass.isEmpty()) w += QStringLiteral(" from ") + compass;
        if (hasNumIn(place, "gusts", 0, 2000))
            w += QStringLiteral(", gusts ")
                + weatherunits::formatWind(num(place, "gusts"),
                                           windUnit);
        QString beaufort = str(place, "beaufortLabel");
        if (!beaufort.isEmpty() && hasNumIn(place, "beaufort", 0, 12))
            w += QStringLiteral(" (Beaufort ")
                + QString::number(qRound(num(place, "beaufort")))
                + QStringLiteral(", ") + beaufort.toLower()
                + QLatin1Char(')');
        detail << w;
    }
    if (hasTemp(place, "heatIndex"))
        detail << QStringLiteral("Heat index ")
            + temp(num(place, "heatIndex"), fahrenheit);
    if (hasTemp(place, "windChill"))
        detail << QStringLiteral("Wind chill ")
            + temp(num(place, "windChill"), fahrenheit);
    if (hasTemp(place, "wetBulb"))
        detail << QStringLiteral("Wet-bulb ")
            + temp(num(place, "wetBulb"), fahrenheit);
    if (hasTemp(place, "humidex")) {
        QString h = QStringLiteral("Humidex ")
            + QString::number(qRound(num(place, "humidex")));
        QString cat = str(place, "humidexCategory");
        if (!cat.isEmpty())
            h += QStringLiteral(" (") + cat.toLower() + QLatin1Char(')');
        detail << h;
    }
    if (hasTemp(place, "frostPoint"))
        detail << QStringLiteral("Frost point ")
            + temp(num(place, "frostPoint"), fahrenheit);
    if (hasNumIn(place, "vpdKpa", 0, 100))
        detail << QStringLiteral("Vapour-pressure deficit ")
            + QString::number(num(place, "vpdKpa"), 'f', 2)
            + QStringLiteral(" kPa");
    if (hasNumIn(place, "diurnalRange", 0, 100))
        detail << QStringLiteral("Day–night swing ")
            + weatherderived::formatTempDelta(
                  num(place, "diurnalRange"), fahrenheit)
                  .remove(QLatin1Char('+'));
    if (hasNumIn(place, "pressure", 100, 2000)) {
        QString pr = QStringLiteral("Pressure ")
            + weatherunits::formatPressure(num(place, "pressure"),
                                           pressureUnit);
        QString trend = str(place, "pressureTrendWord");
        if (!trend.isEmpty())
            pr += QStringLiteral(" (") + trend.toLower()
                + QStringLiteral(", 3 h)");
        if (hasNumIn(place, "pressureRate", -100, 100))
            pr += QStringLiteral(" · ")
                + (num(place, "pressureRate") >= 0
                       ? QStringLiteral("+") : QString())
                + QString::number(num(place, "pressureRate"), 'f', 2)
                + QStringLiteral(" hPa/h");
        detail << pr;
    }
    if (hasPct(place, "humidity")) {
        QString hum = QStringLiteral("Humidity ")
            + QString::number(qRound(num(place, "humidity")))
            + QLatin1Char('%');
        QString band = str(place, "humidityBand");
        if (!band.isEmpty())
            hum += QStringLiteral(" (") + band.toLower()
                + QLatin1Char(')');
        detail << hum;
    }
    if (hasNumIn(place, "precip", 0, 10000))
        detail << QStringLiteral("Precipitation ")
            + weatherunits::formatPrecip(num(place, "precip"),
                                         precipUnit)
            + QStringLiteral(" last hour");
    if (hasNumIn(place, "visibility", 0, 1000))
        detail << QStringLiteral("Visibility ")
            + weatherunits::formatVisibility(
                  num(place, "visibility"), distanceUnit);
    if (hasNumIn(place, "uvMax", 0, 50)) {
        QString uv = QStringLiteral("UV max ")
            + QString::number(num(place, "uvMax"), 'f', 1);
        QString cat = weatherderived::uvCategory(num(place, "uvMax"));
        if (!cat.isEmpty()) uv += QStringLiteral(" (") + cat + QLatin1Char(')');
        detail << uv;
    }
    if (hasNumIn(place, "aqi", 0, 1000)) {
        QString aqi = QStringLiteral("US AQI ")
            + QString::number(qRound(num(place, "aqi")));
        QString cat = weatherderived::aqiCategory(num(place, "aqi"));
        if (!cat.isEmpty()) aqi += QStringLiteral(" (") + cat + QLatin1Char(')');
        detail << aqi;
    }
    if (hasNumIn(place, "aqiEu", 0, 1000)) {
        QString eu = QStringLiteral("European AQI ")
            + QString::number(qRound(num(place, "aqiEu")));
        QString cat = str(place, "europeanAqiCategory");
        if (!cat.isEmpty())
            eu += QStringLiteral(" (") + cat + QLatin1Char(')');
        detail << eu;
    }
    {
        QString dom = str(place, "dominantPollutant");
        if (!dom.isEmpty() && hasNumIn(place, "dominantPollutantValue", 0, 100000)) {
            QString line = QStringLiteral("Main pollutant ") + dom
                + QStringLiteral(" ")
                + QString::number(
                      num(place, "dominantPollutantValue"), 'f', 0)
                + QStringLiteral(" µg/m³");
            if (hasNumIn(place, "dominantPollutantRatio", 0, 1000))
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
        if (hasNumIn(place, "daylightMinutes", 0, 1440))
            sun += QStringLiteral(", daylight ")
                + weatherderived::formatDurationMinutes(
                      qRound(num(place, "daylightMinutes")));
        QString noon = str(place, "solarNoon");
        if (!noon.isEmpty())
            sun += QStringLiteral(", solar noon ") + noon;
        if (hasNumIn(place, "daylightChangeMinutes", -1440, 1440)) {
            int change = qRound(num(place, "daylightChangeMinutes"));
            if (change != 0)
                sun += QStringLiteral(", daylight ")
                    + (change > 0 ? QStringLiteral("+")
                                  : QStringLiteral("−"))
                    + QString::number(qAbs(change))
                    + QStringLiteral(" min tomorrow");
        }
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
        if (label.isEmpty() || !hasTemp(h, "temp")) continue;
        QString entry = label + QLatin1Char(' ')
            + temp(num(h, "temp"), fahrenheit);
        if (hasPct(h, "precipProb") && num(h, "precipProb") > 0)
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
        if (hasTemp(d, "hi") && hasTemp(d, "lo"))
            bits << QStringLiteral("H ")
                + temp(num(d, "hi"), fahrenheit)
                + QStringLiteral(" / L ")
                + temp(num(d, "lo"), fahrenheit);
        if (hasPct(d, "precipProb") && num(d, "precipProb") > 0)
            bits << QString::number(qRound(num(d, "precipProb")))
                + QStringLiteral("% precip");
        if (hasNumIn(place, "tomorrowHiDelta", -100, 100))
            bits << QStringLiteral("high ")
                + weatherderived::formatTempDelta(
                      num(place, "tomorrowHiDelta"), fahrenheit)
                + QStringLiteral(" vs today");
        if (hasNumIn(d, "sunshineHours", 0, 24))
            bits << QString::number(num(d, "sunshineHours"), 'f', 1)
                + QStringLiteral(" h sunshine expected");
        if (hasNumIn(d, "snowSum", 0, 10000) && num(d, "snowSum") > 0)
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
        if (hasNumIn(place, "precipNext24Mm", 0, 10000))
            bits << weatherunits::formatPrecip(
                        num(place, "precipNext24Mm"), precipUnit)
                    + QStringLiteral(" expected in 24 h");
        if (hasPct(place, "precipPeakProb")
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
        if (hasNumIn(place, "snowNext24Cm", 0, 10000)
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
        if (hasNumIn(place, "sunshineFraction", 0, 1))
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
            if (hasPct(place, "moonIllum"))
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
        if (hasNumIn(place, "moonDistanceKm", 200000, 600000))
            bits << QString::number(
                        qRound(num(place, "moonDistanceKm") / 1000.0)
                        * 1000)
                + QStringLiteral(" km away (approx)");
        QString moonTrend = str(place, "moonTrend");
        if (!moonTrend.isEmpty()) bits << moonTrend.toLower();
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
        if (!pollenType.isEmpty() && hasNumIn(place, "pollenValue", 0, 100000)) {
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
                && hasNumIn(place, "pollenPeakValue", 0, 100000)) {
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
        if (!trend.isEmpty() && hasNumIn(place, "tempDelta6h", -100, 100))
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
        if (hasNumIn(place, "capePeak", 1000, 20000)) {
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
        if (hasNumIn(place, "radiationPeak", 0, 2000)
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

    // Activity scores + driving/garden (derived heuristics,
    // labelled; present only when stamped at fetch time).
    {
        QStringList bits;
        auto scoreBit = [&](const char* label, const char* scoreKey,
                            const char* wordKey) {
            if (!hasNumIn(place, scoreKey, 0, 100)) return;
            QString bit = QString::fromLatin1(label)
                + QStringLiteral(" ")
                + QString::number(qRound(num(place, scoreKey)))
                + QStringLiteral("/100");
            QString word = str(place, wordKey);
            if (!word.isEmpty())
                bit += QStringLiteral(" (") + word.toLower()
                    + QLatin1Char(')');
            bits << bit;
        };
        scoreBit("running", "runScore", "runWord");
        scoreBit("cycling", "cycleScore", "cycleWord");
        scoreBit("laundry drying", "laundryScore", "laundryWord");
        scoreBit("stargazing tonight", "starScore", "starWord");
        if (!bits.isEmpty())
            lines << QStringLiteral("Activity (derived heuristic): ")
                + bits.join(QStringLiteral(" · "));
        QStringList care;
        QString driving = str(place, "drivingRisk");
        if (!driving.isEmpty()) care << driving.toLower();
        QString garden = str(place, "gardenAdvice");
        if (!garden.isEmpty())
            care << QStringLiteral("garden: ") + garden.toLower();
        if (!care.isEmpty())
            lines << QStringLiteral("Out and about (derived): ")
                + care.join(QStringLiteral(" · "));
    }
    // Health bands: only non-low risk is worth a line, plus the
    // rough fair-skin burn estimate at peak UV.
    {
        QStringList bits;
        QString heat = str(place, "heatHealth");
        if (!heat.isEmpty()
            && !heat.startsWith(QStringLiteral("Low")))
            bits << heat.toLower();
        QString cold = str(place, "coldStress");
        if (!cold.isEmpty()
            && !cold.startsWith(QStringLiteral("Low"))) {
            QString bit = cold.toLower();
            QString chill = str(place, "windChillCategory");
            if (!chill.isEmpty())
                bit += QStringLiteral(" (") + chill.toLower()
                    + QStringLiteral(" wind chill)");
            bits << bit;
        }
        if (hasNumIn(place, "uvBurnMinutes", 0, 10000))
            bits << QStringLiteral("unprotected fair skin could "
                                   "burn in ~")
                + QString::number(
                      qRound(num(place, "uvBurnMinutes")))
                + QStringLiteral(" min at peak UV (rough estimate)");
        if (!bits.isEmpty())
            lines << QStringLiteral("Health (derived): ")
                + bits.join(QStringLiteral(" · "));
    }
    // Rain timing + early morning + weekend (derived outlooks).
    {
        QStringList bits;
        if (place.value(QStringLiteral("rainNow")).toBool()) {
            if (hasNumIn(place, "rainStopInHours", 0, 48)
                && num(place, "rainStopInHours") > 0) {
                QString bit = QStringLiteral("rain easing by ");
                QString label = str(place, "rainStopLabel");
                bit += label.isEmpty()
                    ? QString::number(
                          qRound(num(place, "rainStopInHours")))
                          + QStringLiteral(" h from now")
                    : label;
                bits << bit;
            } else {
                bits << QStringLiteral(
                    "rain through the next 24 h (no dry hour)");
            }
        }
        if (hasNumIn(place, "dryWindowHours", 0, 24)
            && num(place, "dryWindowHours") >= 3) {
            QString bit = QStringLiteral("longest dry window ")
                + QString::number(qRound(num(place, "dryWindowHours")))
                + QStringLiteral(" h");
            QString from = str(place, "dryWindowFrom");
            QString until = str(place, "dryWindowUntil");
            if (!from.isEmpty() && !until.isEmpty())
                bit += QStringLiteral(" (") + from
                    + QStringLiteral("–") + until + QLatin1Char(')');
            bits << bit;
        }
        QString morning = str(place, "morningWord");
        if (!morning.isEmpty()
            && !morning.startsWith(QStringLiteral("No ")))
            bits << morning.toLower();
        if (!bits.isEmpty())
            lines << QStringLiteral("Rain timing (derived): ")
                + bits.join(QStringLiteral(" · "));
    }
    {
        QStringList bits;
        QString weekendLabel = str(place, "weekendLabel");
        if (!weekendLabel.isEmpty()) {
            bits << QStringLiteral("Weekend (") + weekendLabel
                + QLatin1Char(')');
            if (hasTemp(place, "weekendAvgHi")
                && hasTemp(place, "weekendAvgLo"))
                bits << QStringLiteral("H ")
                    + temp(num(place, "weekendAvgHi"), fahrenheit)
                    + QStringLiteral(" / L ")
                    + temp(num(place, "weekendAvgLo"), fahrenheit);
            if (hasPct(place, "weekendMaxProb"))
                bits << QString::number(
                            qRound(num(place, "weekendMaxProb")))
                    + QStringLiteral("% peak precip chance");
            if (hasNumIn(place, "weekendPrecipMm", 0, 10000))
                bits << weatherunits::formatPrecip(
                            num(place, "weekendPrecipMm"), precipUnit)
                    + QStringLiteral(" total");
            QString word = str(place, "weekendWord");
            if (!word.isEmpty()) bits << word.toLower();
            if (bits.size() > 1)
                lines << bits.join(QStringLiteral(" · "));
        }
        if (hasNumIn(place, "warmRank", 1, 366)
            && hasNumIn(place, "warmRankTotal", 1, 366))
            lines << QStringLiteral("Today is the #")
                + QString::number(qRound(num(place, "warmRank")))
                + QStringLiteral(" warmest of the next ")
                + QString::number(qRound(num(place, "warmRankTotal")))
                + QStringLiteral(" days (by high)");
    }


    // Depth batch 4 (derived/heuristic, labelled; stamped keys only).
    {
        QStringList bits;
        if (!str(place,"feelsExplain").isEmpty()) {
            QString b=str(place,"feelsExplain").toLower();
            if (hasNumIn(place,"feelsDelta",-100,100))
                b+=QStringLiteral(" (")+weatherderived::formatTempDelta(num(place,"feelsDelta"),fahrenheit)+QStringLiteral(" vs actual)");
            bits<<b;
        }
        if (!str(place,"umbrellaAdvice").isEmpty()) bits<<str(place,"umbrellaAdvice").toLower();
        if (!str(place,"clothingLayers").isEmpty()) bits<<QStringLiteral("layers: ")+str(place,"clothingLayers").toLower();
        if (!bits.isEmpty()) lines<<QStringLiteral("Feels & clothing (derived): ")+bits.join(QStringLiteral(" · "));
        bits.clear();
        if (!str(place,"windDistText").isEmpty()) bits<<QStringLiteral("wind mostly ")+str(place,"windDistText");
        if (!str(place,"precipTimeline").isEmpty()) bits<<QStringLiteral("precip timeline: ")+str(place,"precipTimeline");
        if (!str(place,"stormWord").isEmpty()) bits<<str(place,"stormWord").toLower();
        if (!str(place,"snowIceWord").isEmpty()) bits<<str(place,"snowIceWord").toLower();
        if (hasNumIn(place,"snowDepthMaxCm",0,10000) && num(place,"snowDepthMaxCm")>0)
            bits<<QStringLiteral("snow depth up to ")+QString::number(num(place,"snowDepthMaxCm"),'f',1)+QStringLiteral(" cm");
        if (!str(place,"fogAdvice").isEmpty()) bits<<str(place,"fogAdvice").toLower();
        if (!bits.isEmpty()) lines<<QStringLiteral("Next 24 h detail (derived): ")+bits.join(QStringLiteral(" · "));
        bits.clear();
        if (hasNumIn(place,"aqi",0,1000)) {
            QString adv=weatherderived::aqiHealthAdvice(num(place,"aqi"));
            if (!adv.isEmpty()) bits<<QStringLiteral("air: ")+adv.toLower();
        }
        if (!str(place,"uvAdviceRefined").isEmpty()) bits<<str(place,"uvAdviceRefined").toLower();
        if (!bits.isEmpty()) lines<<QStringLiteral("Health advice (derived): ")+bits.join(QStringLiteral(" · "));
        bits.clear();
        if (!str(place,"tempAnomalyWord").isEmpty() && hasNumIn(place,"tempAnomaly",-100,100))
            bits<<str(place,"tempAnomalyWord").toLower()+QStringLiteral(" (")+weatherderived::formatTempDelta(num(place,"tempAnomaly"),fahrenheit)+QStringLiteral(" vs forecast mean high)");
        if (!str(place,"forecastExtremes").isEmpty()) bits<<str(place,"forecastExtremes");
        if (!bits.isEmpty()) lines<<QStringLiteral("Forecast context (derived): ")+bits.join(QStringLiteral(" · "));
        bits.clear();
        if (!str(place,"commuteMorning").isEmpty()) bits<<QStringLiteral("morning commute (07–09): ")+str(place,"commuteMorning");
        if (!str(place,"commuteEvening").isEmpty()) bits<<QStringLiteral("evening commute (17–19): ")+str(place,"commuteEvening");
        if (!bits.isEmpty()) lines<<QStringLiteral("Commute (derived): ")+bits.join(QStringLiteral(" · "));
        bits.clear();
        if (!str(place,"petHint").isEmpty()) bits<<str(place,"petHint");
        if (!str(place,"plantHint").isEmpty()) bits<<str(place,"plantHint");
        if (hasNumIn(place,"solarKwhPerKwp",0,20))
            bits<<QStringLiteral("solar estimate ~")+QString::number(num(place,"solarKwhPerKwp"),'f',2)+QStringLiteral(" kWh per kWp next 24 h (rough, derived)");
        if (!bits.isEmpty()) lines<<QStringLiteral("Home & pets (derived heuristic): ")+bits.join(QStringLiteral(" · "));
        QString note=str(place,"note");
        if (!note.isEmpty()) lines<<QStringLiteral("Your note: ")+note;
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
    if (nowEpoch > 0 && hasNumIn(place, "fetchedAt", 0, 4102444800.0)) {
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

QString summaryMarkdown(const QVariantMap& place, bool fahrenheit,
                        weatherunits::WindUnit windUnit,
                        weatherunits::PressureUnit pressureUnit,
                        weatherunits::PrecipUnit precipUnit,
                        weatherunits::DistanceUnit distanceUnit,
                        qint64 nowEpoch) {
    QString text = summaryText(place, fahrenheit, windUnit,
                               pressureUnit, precipUnit,
                               distanceUnit, nowEpoch);
    if (text.isEmpty()) return QString();
    QStringList in = text.split(QLatin1Char('\n'));
    QStringList out;
    out << QStringLiteral("# ") + in.first();
    for (int i = 1; i < in.size(); ++i) {
        const QString& line = in.at(i);
        // The provenance footer stays a footer, in italics.
        if (i == in.size() - 1
            && (line.startsWith(QStringLiteral("Updated"))
                || line.startsWith(QStringLiteral("Stale"))))
            out << QStringLiteral("_") + line + QStringLiteral("_");
        else
            out << QStringLiteral("- ") + line;
    }
    return out.join(QLatin1Char('\n'));
}


namespace {
// Columns: label,temp,feels,precipProb,precipMm,windKmh,gustKmh,uv,humidity,condition
QString cellNum(const QVariantMap& h, const char* key, int prec=1) {
    if (!hasNum(h,key)) return QString();
    return QString::number(num(h,key),'f',prec);
}
QString csvEscape(QString v) {
    if (v.contains(QLatin1Char(','))||v.contains(QLatin1Char('"'))||v.contains(QLatin1Char('\n')))
        return QLatin1Char('"')+v.replace(QLatin1Char('"'),QStringLiteral("\"\""))+QLatin1Char('"');
    return v;
}
QStringList hourlyRow(const QVariantMap& h, bool fahrenheit) {
    auto t=[&](const char* k)->QString{
        if (!hasTemp(h,k)) return QString();
        double v=num(h,k); if (fahrenheit) v=v*9.0/5.0+32.0;
        return QString::number(v,'f',1);
    };
    QString prob = hasPct(h,"precipProb")
        ? QString::number(qRound(num(h,"precipProb"))) : QString();
    QString uv = hasNumIn(h,"uv",0,50) ? cellNum(h,"uv") : QString();
    return {str(h,"label"), t("temp"), t("feels"), prob,
            hasNumIn(h,"precip",0,10000) ? cellNum(h,"precip",2) : QString(),
            hasNumIn(h,"wind",0,2000) ? cellNum(h,"wind",0) : QString(),
            hasNumIn(h,"gust",0,2000) ? cellNum(h,"gust",0) : QString(),
            uv, hasPct(h,"humidity") ? cellNum(h,"humidity",0) : QString(),
            str(h,"condition")};
}
QStringList hourlyHeader(bool fahrenheit) {
    QString u=fahrenheit?QStringLiteral("temp_f"):QStringLiteral("temp_c");
    QString f=fahrenheit?QStringLiteral("feels_f"):QStringLiteral("feels_c");
    return {QStringLiteral("hour"),u,f,QStringLiteral("precip_prob_pct"),
            QStringLiteral("precip_mm"),QStringLiteral("wind_kmh"),
            QStringLiteral("gust_kmh"),QStringLiteral("uv"),
            QStringLiteral("humidity_pct"),QStringLiteral("condition")};
}
} // namespace
QString hourlyCsv(const QVariantMap& place, bool fahrenheit) {
    QVariantList hours=place.value(QStringLiteral("hourly")).toList();
    if (!place.value(QStringLiteral("hasData")).toBool()||hours.isEmpty()) return QString();
    QStringList lines;
    QStringList hdr; for (const QString& c: hourlyHeader(fahrenheit)) hdr<<csvEscape(c);
    lines<<hdr.join(QLatin1Char(','));
    for (const QVariant& v: hours) {
        QStringList cells; for (const QString& c: hourlyRow(v.toMap(),fahrenheit)) cells<<csvEscape(c);
        lines<<cells.join(QLatin1Char(','));
    }
    return lines.join(QLatin1Char('\n'));
}
QString hourlyMarkdownTable(const QVariantMap& place, bool fahrenheit) {
    QVariantList hours=place.value(QStringLiteral("hourly")).toList();
    if (!place.value(QStringLiteral("hasData")).toBool()||hours.isEmpty()) return QString();
    QStringList lines;
    lines<<QStringLiteral("| ")+hourlyHeader(fahrenheit).join(QStringLiteral(" | "))+QStringLiteral(" |");
    lines<<QStringLiteral("|---|---|---|---|---|---|---|---|---|---|");
    for (const QVariant& v: hours) {
        QStringList cells=hourlyRow(v.toMap(),fahrenheit);
        for (QString& c: cells) c.replace(QLatin1Char('|'),QStringLiteral("\\|"));
        lines<<QStringLiteral("| ")+cells.join(QStringLiteral(" | "))+QStringLiteral(" |");
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace weathersummary
