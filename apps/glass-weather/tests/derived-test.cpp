// Harness for src/derived.* — comfort formulas only inside their
// published domains (heat index / wind chill / wet-bulb), sun math
// from real sunrise/sunset strings, precip/alert/week roll-ups that
// never zero-fill missing fields, and honest cache-age labels.
#include "derived.h"
#include <QCoreApplication>
#include <QVariantList>
#include <QVariantMap>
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
static void checkNear(std::optional<double> got, double want,
                      double eps, const char* what) {
    checks++;
    if (!got || std::abs(*got - want) > eps) {
        failures++;
        std::printf("FAIL: %s\n  got:  %s\n  want: %f\n", what,
                    got ? qPrintable(QString::number(*got))
                        : "(none)",
                    want);
    }
}

using namespace weatherderived;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const double nan = std::numeric_limits<double>::quiet_NaN();

    // Heat index (Rothfusz): 90 °F / 70 % RH ≈ 105 °F ≈ 40.6 °C.
    checkNear(heatIndexC(32.22, 70), 40.6, 0.6, "heat index 90F/70%");
    check(!heatIndexC(25.0, 90), "heat index below 80F domain");
    check(!heatIndexC(35.0, 0), "heat index zero humidity");
    check(!heatIndexC(35.0, 101), "heat index humidity >100");
    check(!heatIndexC(nan, 50), "heat index NaN temp");
    // High-humidity adjustment branch stays finite and hotter.
    check(heatIndexC(30.0, 95).value_or(0) > 30.0,
          "heat index humid adjustment");

    // Wind chill (Environment Canada): -10 °C, 30 km/h ≈ -19.5 °C.
    checkNear(windChillC(-10.0, 30.0), -19.5, 0.3, "wind chill -10/30");
    checkNear(windChillC(0.0, 20.0), -5.2, 0.3, "wind chill 0/20");
    check(!windChillC(15.0, 60.0), "wind chill warm domain");
    check(!windChillC(-10.0, 4.8), "wind chill calm domain");
    check(!windChillC(-10.0, -5.0), "wind chill negative wind");

    // Dew point (Magnus): 30 °C / 50 % ≈ 18.4 °C; saturated = temp.
    checkNear(dewPointC(30.0, 50.0), 18.4, 0.3, "dew point 30/50");
    checkNear(dewPointC(20.0, 100.0), 20.0, 0.01, "dew point saturated");
    check(!dewPointC(20.0, 0.0), "dew point zero humidity");

    // Wet-bulb (Stull): 30 °C / 50 % ≈ 22.3 °C, below air temp.
    checkNear(wetBulbC(30.0, 50.0), 22.3, 0.6, "wet bulb 30/50");
    check(!wetBulbC(30.0, 2.0), "wet bulb below RH validity");
    check(!wetBulbC(60.0, 50.0), "wet bulb above temp validity");

    // Absolute humidity: 25 °C / 50 % ≈ 11.5 g/m3.
    checkNear(absoluteHumidityGm3(25.0, 50.0), 11.5, 0.4,
              "absolute humidity 25/50");
    check(!absoluteHumidityGm3(25.0, 0.0), "abs humidity zero RH");

    // Feels-like driver picks the governing effect only.
    checkEq(feelsLikeDriver(33.0, 75.0, 5.0),
            QStringLiteral("heat index"), "driver heat");
    checkEq(feelsLikeDriver(-5.0, 60.0, 40.0),
            QStringLiteral("wind chill"), "driver chill");
    checkEq(feelsLikeDriver(20.0, 50.0, 10.0), QString(),
            "driver none mild");
    checkEq(dewPointComfort(8.0), QStringLiteral("Dry"), "dew dry");
    checkEq(dewPointComfort(19.0), QStringLiteral("Very humid"),
            "dew very humid");
    checkEq(dewPointComfort(nan), QString(), "dew comfort NaN");

    // UV / AQI bands match WHO / EPA edges.
    checkEq(uvCategory(2.9), QStringLiteral("Low"), "uv low edge");
    checkEq(uvCategory(3.0), QStringLiteral("Moderate"), "uv mod edge");
    checkEq(uvCategory(11.0), QStringLiteral("Extreme"), "uv extreme");
    checkEq(uvCategory(-1.0), QString(), "uv negative");
    check(!uvAdvice(9.0).isEmpty(), "uv advice present");
    checkEq(aqiCategory(50), QStringLiteral("Good"), "aqi good edge");
    checkEq(aqiCategory(51), QStringLiteral("Moderate"), "aqi mod");
    checkEq(aqiCategory(301), QStringLiteral("Hazardous"), "aqi haz");
    checkEq(aqiCategory(-3), QString(), "aqi negative");

    // Beaufort + 16-point compass.
    check(beaufort(0.5) == 0, "beaufort calm");
    check(beaufort(14.0) == 3, "beaufort gentle");
    check(beaufort(118.0) == 12, "beaufort hurricane");
    check(beaufort(-1.0) == -1, "beaufort invalid");
    checkEq(beaufortLabel(35.0), QStringLiteral("Fresh breeze"),
            "beaufort label");
    checkEq(compass16(0), QStringLiteral("N"), "compass N");
    checkEq(compass16(22.5), QStringLiteral("NNE"), "compass NNE");
    checkEq(compass16(359), QStringLiteral("N"), "compass wrap");
    checkEq(compass16(-45), QStringLiteral("NW"), "compass negative");
    checkEq(compass16(720 + 90), QStringLiteral("E"), "compass >360");
    checkEq(compass16(nan), QString(), "compass NaN");

    // Visibility / cloud words, sentinel-safe.
    checkEq(visibilityCategory(0.1), QStringLiteral("Thick fog"),
            "vis fog");
    checkEq(visibilityCategory(-1.0), QString(), "vis sentinel");
    checkEq(visibilityCategory(24.1), QStringLiteral("Very clear"),
            "vis clear");
    checkEq(cloudCoverWord(5), QStringLiteral("Clear"), "cloud clear");
    checkEq(cloudCoverWord(95), QStringLiteral("Overcast"),
            "cloud overcast");
    checkEq(cloudCoverWord(101), QString(), "cloud invalid");

    // Sun math from place-local strings.
    check(parseClockMinutes(QStringLiteral("06:58")) == 418,
          "parse clock");
    check(!parseClockMinutes(QStringLiteral("6:58")), "parse short");
    check(!parseClockMinutes(QStringLiteral("24:00")), "parse 24h");
    check(!parseClockMinutes(QStringLiteral("ab:cd")), "parse junk");
    check(daylightMinutes(QStringLiteral("06:58"),
                          QStringLiteral("18:12")) == 674,
          "daylight length");
    check(!daylightMinutes(QStringLiteral("18:12"),
                           QStringLiteral("06:58")),
          "daylight inverted (polar, unsaid)");
    checkEq(solarNoon(QStringLiteral("06:58"),
                      QStringLiteral("18:12")),
            QStringLiteral("12:35"), "solar noon");
    checkEq(solarNoon(QStringLiteral("x"), QStringLiteral("18:12")),
            QString(), "solar noon invalid");
    checkNear(sunProgress(418, QStringLiteral("06:58"),
                          QStringLiteral("18:12")),
              0.0, 1e-9, "sun progress sunrise");
    checkNear(sunProgress(755, QStringLiteral("06:58"),
                          QStringLiteral("18:12")),
              0.5, 0.01, "sun progress noon");
    checkNear(sunProgress(0, QStringLiteral("06:58"),
                          QStringLiteral("18:12")),
              0.0, 1e-9, "sun progress clamped night");
    check(!sunProgress(600, QString(), QString()), "sun progress junk");
    checkEq(formatDurationMinutes(674), QStringLiteral("11 h 14 min"),
            "duration h+min");
    checkEq(formatDurationMinutes(45), QStringLiteral("45 min"),
            "duration min");
    checkEq(formatDurationMinutes(120), QStringLiteral("2 h"),
            "duration h");
    checkEq(formatDurationMinutes(-5), QString(), "duration negative");

    // Temperature deltas convert as deltas (no +32).
    checkEq(formatTempDelta(5.0, false), QStringLiteral("+5°C"),
            "delta C");
    checkEq(formatTempDelta(5.0, true), QStringLiteral("+9°F"),
            "delta F");
    checkEq(formatTempDelta(-2.0, true), QStringLiteral("-4°F"),
            "delta F negative");
    checkEq(formatTempDelta(0.1, false), QStringLiteral("0°C"),
            "delta rounds to zero, no plus");
    checkEq(formatTempDelta(nan, false), QStringLiteral("—"),
            "delta NaN");

    // Pressure tendency.
    checkEq(pressureTrendWord(-2.5), QStringLiteral("Falling rapidly"),
            "trend rapid fall");
    checkEq(pressureTrendWord(-0.5), QStringLiteral("Steady"),
            "trend steady edge");
    checkEq(pressureTrendWord(1.0), QStringLiteral("Rising"),
            "trend rising");
    checkEq(pressureTrendWord(nan), QString(), "trend NaN");
    QVariantList series{1010.0, 1011.0, 1012.0, 1015.0};
    checkNear(seriesDelta(series, 3, 3), 5.0, 1e-9, "series delta");
    check(!seriesDelta(series, 2, 3), "series delta out of range");
    check(!seriesDelta(QVariantList{1010.0, QVariant(), 1012.0}, 2, 2)
              .has_value() == false,
          "series delta endpoints present");
    check(!seriesDelta(QVariantList{QVariant(), 1011.0}, 1, 1),
          "series delta missing endpoint");

    // Precipitation outlook: missing fields stay absent.
    QVariantList hourly{
        QVariantMap{{QStringLiteral("label"), QStringLiteral("Now")},
                    {QStringLiteral("precipProb"), 10},
                    {QStringLiteral("precip"), 0.0}},
        QVariantMap{{QStringLiteral("label"), QStringLiteral("15:00")},
                    {QStringLiteral("precipProb"), 80},
                    {QStringLiteral("precip"), 2.5}},
        QVariantMap{{QStringLiteral("label"), QStringLiteral("16:00")},
                    {QStringLiteral("precipProb"), 60},
                    {QStringLiteral("precip"), 1.0}}};
    PrecipOutlook o = precipOutlook(hourly);
    check(o.peakProb == 80, "outlook peak prob");
    checkEq(o.peakLabel, QStringLiteral("15:00"), "outlook peak hour");
    checkEq(o.firstLikelyLabel, QStringLiteral("15:00"),
            "outlook first likely");
    checkNear(o.totalMm, 3.5, 1e-9, "outlook total");
    check(o.wetHours == 2, "outlook wet hours");
    PrecipOutlook empty = precipOutlook(QVariantList{});
    check(empty.peakProb == -1 && !empty.totalMm,
          "outlook empty absent, not zero");
    check(precipProbFraction(50) == 0.5, "prob fraction");
    check(precipProbFraction(140) == 1.0, "prob fraction clamp");
    check(precipProbFraction(nan) == 0.0, "prob fraction NaN");

    // Alert roll-up: severity counts, official count, junk rows out.
    QVariantList alerts{
        QVariantMap{{QStringLiteral("title"), QStringLiteral("Heat")},
                    {QStringLiteral("severity"), QStringLiteral("severe")},
                    {QStringLiteral("official"), false}},
        QVariantMap{{QStringLiteral("title"), QStringLiteral("Flood")},
                    {QStringLiteral("severity"), QStringLiteral("warning")},
                    {QStringLiteral("official"), true}},
        QVariantMap{{QStringLiteral("title"), QString()},
                    {QStringLiteral("severity"), QStringLiteral("extreme")},
                    {QStringLiteral("official"), true}}};
    AlertSummary s = alertSummary(alerts);
    check(s.total == 2 && s.official == 1 && s.severe == 1
              && s.warning == 1,
          "alert summary counts");
    checkEq(s.highest, QStringLiteral("severe"), "alert highest");
    checkEq(alertSummaryText(alerts),
            QStringLiteral("2 alerts · highest Severe · 1 official"),
            "alert summary text");
    checkEq(alertSummaryText(QVariantList{}), QString(),
            "alert summary empty");

    // Week insights skip days missing a field.
    QVariantList daily{
        QVariantMap{{QStringLiteral("day"), QStringLiteral("Today")},
                    {QStringLiteral("hi"), 34.0},
                    {QStringLiteral("lo"), 21.0},
                    {QStringLiteral("precipSum"), 0.0}},
        QVariantMap{{QStringLiteral("day"), QStringLiteral("Tue")},
                    {QStringLiteral("hi"), 36.0},
                    {QStringLiteral("lo"), 19.0},
                    {QStringLiteral("precipSum"), 12.0}},
        QVariantMap{{QStringLiteral("day"), QStringLiteral("Wed")},
                    {QStringLiteral("hi"), 32.0}}};
    WeekInsights w = weekInsights(daily);
    checkEq(w.warmestDay, QStringLiteral("Tue"), "week warmest");
    checkEq(w.coldestDay, QStringLiteral("Tue"), "week coldest");
    checkEq(w.wettestDay, QStringLiteral("Tue"), "week wettest");
    checkNear(w.avgHiC, 34.0, 1e-9, "week avg hi");
    checkNear(w.avgLoC, 20.0, 1e-9, "week avg lo skips missing");
    checkNear(w.totalPrecipMm, 12.0, 1e-9, "week precip total");
    WeekInsights wEmpty = weekInsights(QVariantList{});
    check(!wEmpty.avgHiC && wEmpty.warmestDay.isEmpty(),
          "week empty absent");

    // Cache staleness tiers + age labels (clock skew never negative).
    const qint64 now = 1800000000;
    check(stalenessTier(now - 60, now) == Staleness::Fresh, "tier fresh");
    check(stalenessTier(now - 3600, now) == Staleness::Aging,
          "tier aging");
    check(stalenessTier(now - 5 * 3600, now) == Staleness::Stale,
          "tier stale");
    check(stalenessTier(now - 2 * 86400, now) == Staleness::VeryStale,
          "tier very stale");
    check(stalenessTier(0, now) == Staleness::VeryStale,
          "tier unknown fetch");
    checkEq(cacheAgeLabel(now - 30, now), QStringLiteral("just now"),
            "age just now");
    checkEq(cacheAgeLabel(now - 5 * 60, now),
            QStringLiteral("5 min ago"), "age minutes");
    checkEq(cacheAgeLabel(now - 2 * 3600, now),
            QStringLiteral("2 h ago"), "age hours");
    checkEq(cacheAgeLabel(now - 3 * 86400, now),
            QStringLiteral("3 d ago"), "age days");
    checkEq(cacheAgeLabel(now + 600, now), QStringLiteral("just now"),
            "age clock skew");
    checkEq(cacheAgeLabel(0, now), QString(), "age unknown");

    // Hourly outlooks: UV protection window, temp/feels extremes,
    // peak gust, fog/frost risk, rain start — missing fields skip.
    QVariantList hours{
        QVariantMap{{QStringLiteral("label"), QStringLiteral("Now")},
                    {QStringLiteral("temp"), 18.0},
                    {QStringLiteral("feels"), 17.0},
                    {QStringLiteral("uv"), 1.0},
                    {QStringLiteral("wind"), 10.0},
                    {QStringLiteral("gust"), 20.0},
                    {QStringLiteral("windDir"), 90.0},
                    {QStringLiteral("dewPoint"), 9.0},
                    {QStringLiteral("humidity"), 55},
                    {QStringLiteral("visibilityKm"), 20.0},
                    {QStringLiteral("precipProb"), 10},
                    {QStringLiteral("precip"), 0.0}},
        QVariantMap{{QStringLiteral("label"), QStringLiteral("13:00")},
                    {QStringLiteral("temp"), 27.0},
                    {QStringLiteral("feels"), 29.0},
                    {QStringLiteral("uv"), 7.5},
                    {QStringLiteral("wind"), 18.0},
                    {QStringLiteral("gust"), 44.0},
                    {QStringLiteral("windDir"), 225.0},
                    {QStringLiteral("dewPoint"), 15.0},
                    {QStringLiteral("humidity"), 48},
                    {QStringLiteral("visibilityKm"), 18.0},
                    {QStringLiteral("precipProb"), 20},
                    {QStringLiteral("precip"), 0.0}},
        QVariantMap{{QStringLiteral("label"), QStringLiteral("16:00")},
                    {QStringLiteral("temp"), 24.0},
                    {QStringLiteral("feels"), 24.0},
                    {QStringLiteral("uv"), 3.2},
                    {QStringLiteral("precipProb"), 65},
                    {QStringLiteral("precip"), 0.4}},
        QVariantMap{{QStringLiteral("label"), QStringLiteral("05:00")},
                    {QStringLiteral("temp"), -1.0},
                    {QStringLiteral("feels"), -4.0},
                    {QStringLiteral("uv"), -1.0},
                    {QStringLiteral("dewPoint"), -1.5},
                    {QStringLiteral("humidity"), 97},
                    {QStringLiteral("visibilityKm"), 0.4},
                    {QStringLiteral("precipProb"), 5},
                    {QStringLiteral("precip"), 0.0}}};
    UvOutlook uv = uvOutlook(hours);
    checkNear(uv.peak, 7.5, 1e-9, "uv peak");
    checkEq(uv.peakLabel, QStringLiteral("13:00"), "uv peak label");
    checkEq(uv.protectFrom, QStringLiteral("13:00"), "uv protect from");
    checkEq(uv.protectUntil, QStringLiteral("16:00"), "uv protect until");
    check(uv.hoursAtLeast3 == 2 && uv.hoursAtLeast6 == 1,
          "uv protection hours");
    check(!uvOutlook(QVariantList{}).peak, "uv outlook empty absent");
    TempOutlook to = tempOutlook(hours);
    checkNear(to.minTempC, -1.0, 1e-9, "temp outlook min");
    checkEq(to.maxLabel, QStringLiteral("13:00"), "temp outlook max label");
    checkNear(to.maxFeelsC, 29.0, 1e-9, "feels outlook max");
    WindOutlook wo = windOutlook(hours);
    checkNear(wo.peakGustKmh, 44.0, 1e-9, "peak gust");
    checkEq(wo.peakGustCompass, QStringLiteral("SW"), "peak gust compass");
    checkNear(wo.peakWindKmh, 18.0, 1e-9, "peak sustained wind");
    FogOutlook fo = fogOutlook(hours);
    checkNear(fo.minVisibilityKm, 0.4, 1e-9, "fog min visibility");
    checkEq(fo.word, QStringLiteral("High fog risk"), "fog high risk");
    check(fogOutlook(QVariantList{}).word.isEmpty(),
          "fog no data no word");
    FrostOutlook fro = frostOutlook(hours);
    checkEq(fro.word, QStringLiteral("Frost likely"), "frost likely");
    checkEq(fro.minLabel, QStringLiteral("05:00"), "frost label");
    RainStart rs = rainStart(hours);
    check(rs.inHours == 2 && rs.label == QStringLiteral("16:00"),
          "rain start first likely hour");
    check(rainStart(QVariantList{}).inHours == -1, "rain start none");

    // Pollen bands + dominant type; all-absent stays absent.
    checkEq(pollenCategory(0), QStringLiteral("None"), "pollen none");
    checkEq(pollenCategory(5), QStringLiteral("Low"), "pollen low");
    checkEq(pollenCategory(30), QStringLiteral("Moderate"),
            "pollen moderate");
    checkEq(pollenCategory(100), QStringLiteral("High"), "pollen high");
    checkEq(pollenCategory(500), QStringLiteral("Very high"),
            "pollen very high");
    check(pollenCategory(-1).isEmpty(), "pollen missing empty");
    PollenReading pr = dominantPollen(QVariantMap{
        {QStringLiteral("Grass"), 42.0},
        {QStringLiteral("Birch"), 3.0}});
    check(pr.type == QStringLiteral("Grass")
              && pr.category == QStringLiteral("Moderate"),
          "dominant pollen");
    check(!dominantPollen(QVariantMap{}).value,
          "pollen absent outside coverage");

    // Place comparison: delta vs selected, no-data rows honest.
    QVariantList places{
        QVariantMap{{QStringLiteral("name"), QStringLiteral("Pune")},
                    {QStringLiteral("hasData"), true},
                    {QStringLiteral("temp"), 30.0},
                    {QStringLiteral("condition"),
                     QStringLiteral("Clear sky")},
                    {QStringLiteral("hi"), 33.0},
                    {QStringLiteral("lo"), 19.0}},
        QVariantMap{{QStringLiteral("name"), QStringLiteral("London")},
                    {QStringLiteral("nickname"),
                     QStringLiteral("Work")},
                    {QStringLiteral("hasData"), true},
                    {QStringLiteral("temp"), 12.0}},
        QVariantMap{{QStringLiteral("name"), QStringLiteral("Nowhere")},
                    {QStringLiteral("hasData"), false}}};
    QVariantList rows = placeComparison(places, 0);
    check(rows.size() == 3, "comparison row count");
    checkNear(rows.at(1).toMap().value(QStringLiteral("deltaC"))
                  .toDouble(),
              -18.0, 1e-9, "comparison delta vs selected");
    checkEq(rows.at(1).toMap().value(QStringLiteral("name")).toString(),
            QStringLiteral("Work"), "comparison nickname wins");
    check(!rows.at(2).toMap().contains(QStringLiteral("tempC")),
          "comparison no-data row has no temp");


    // --- Second depth batch ---------------------------------------
    // Humidex: 30 °C / 70 % RH, dew ~23.9 -> humidex ~41.
    checkNear(humidexC(30.0, 70.0), 41.0, 1.5, "humidex 30/70");
    check(!humidexC(15.0, 90.0), "humidex below 20C domain");
    check(!humidexC(30.0, 0.0), "humidex zero humidity");
    checkEq(humidexCategory(25), QStringLiteral("Comfortable"),
            "humidex cat comfortable");
    checkEq(humidexCategory(35), QStringLiteral("Some discomfort"),
            "humidex cat some");
    checkEq(humidexCategory(42), QStringLiteral("Great discomfort"),
            "humidex cat great");
    checkEq(humidexCategory(50), QStringLiteral("Dangerous"),
            "humidex cat dangerous");
    check(humidexCategory(nan).isEmpty(), "humidex cat NaN");

    // VPD: 25 °C / 50 % -> es 3.17 kPa, deficit ~1.58 kPa.
    checkNear(vapourPressureDeficitKpa(25.0, 50.0), 1.58, 0.05,
              "vpd 25/50");
    checkNear(vapourPressureDeficitKpa(25.0, 100.0), 0.0, 1e-9,
              "vpd saturated zero");
    check(!vapourPressureDeficitKpa(25.0, 0.0), "vpd zero RH invalid");
    checkEq(vpdWord(0.2), QStringLiteral("Low drying demand"),
            "vpd word low");
    checkEq(vpdWord(2.5),
            QStringLiteral("Very high drying demand"), "vpd word vhigh");
    check(vpdWord(-1).isEmpty(), "vpd word negative");

    // Frost point above dew point below freezing, absent above.
    auto fp = frostPointC(-10.0);
    check(fp && *fp > -10.0 && *fp < -8.0, "frost point -10 dew");
    check(!frostPointC(2.0), "frost point warm dew absent");
    check(!frostPointC(nan), "frost point NaN");

    // Gust factor / gustiness.
    checkNear(gustFactor(20.0, 36.0), 1.8, 1e-9, "gust factor");
    check(!gustFactor(3.0, 30.0), "gust factor calm absent");
    checkEq(gustinessWord(1.1), QStringLiteral("Steady wind"),
            "gustiness steady");
    checkEq(gustinessWord(1.8), QStringLiteral("Very gusty"),
            "gustiness very");
    check(gustinessWord(-1).isEmpty(), "gustiness invalid");

    // Density altitude: sea-level standard day ~0; hot/high higher.
    checkNear(densityAltitudeM(1013.25, 15.0), 0.0, 1.0,
              "density altitude standard");
    check(densityAltitudeM(850.0, 30.0).value_or(0) > 1800.0,
          "density altitude hot and high");
    check(!densityAltitudeM(100.0, 20.0), "density altitude bad press");

    // Diurnal range.
    checkNear(diurnalRangeC(34.0, 21.0), 13.0, 1e-9, "diurnal range");
    check(!diurnalRangeC(20.0, 25.0), "diurnal hi<lo absent");
    checkEq(diurnalRangeWord(13.0),
            QStringLiteral("Large day–night swing"), "diurnal word");

    // Sunshine fraction.
    checkNear(sunshineFraction(6 * 3600.0, 12 * 3600.0), 0.5, 1e-9,
              "sunshine fraction half");
    checkNear(sunshineFraction(13 * 3600.0, 12 * 3600.0), 1.0, 1e-9,
              "sunshine fraction clamped");
    check(!sunshineFraction(100.0, 0.0), "sunshine no daylight");

    // European AQI / CAPE / cloud layers / moon distance / ET0.
    checkEq(europeanAqiCategory(15), QStringLiteral("Good"), "eaqi good");
    checkEq(europeanAqiCategory(55), QStringLiteral("Moderate"),
            "eaqi moderate");
    checkEq(europeanAqiCategory(120),
            QStringLiteral("Extremely poor"), "eaqi extreme");
    check(europeanAqiCategory(-1).isEmpty(), "eaqi missing");
    checkEq(capeCategory(100), QStringLiteral("Little instability"),
            "cape little");
    checkEq(capeCategory(3000), QStringLiteral("Strong instability"),
            "cape strong");
    check(capeCategory(-5).isEmpty(), "cape negative");
    checkEq(cloudLayerWord(80, 20, 10),
            QStringLiteral("Low cloud dominant"), "cloud low");
    checkEq(cloudLayerWord(5, 5, 5),
            QStringLiteral("Mostly clear aloft"), "cloud clear aloft");
    check(cloudLayerWord(101, 0, 0).isEmpty(), "cloud invalid layer");
    checkEq(moonDistanceWord(357000.0),
            QStringLiteral("Near perigee — closer than usual"),
            "moon perigee");
    checkEq(moonDistanceWord(406000.0),
            QStringLiteral("Near apogee — farther than usual"),
            "moon apogee");
    check(moonDistanceWord(0).isEmpty(), "moon distance invalid");
    checkEq(et0Word(7.0),
            QStringLiteral("Very high evaporation demand"), "et0 word");

    // Dominant pollutant by WHO ratio: PM2.5 60 = 4x guideline
    // beats ozone 150 = 1.5x.
    PollutantReading pol = dominantPollutant(QVariantMap{
        {QStringLiteral("PM2.5"), 60.0},
        {QStringLiteral("Ozone"), 150.0},
        {QStringLiteral("Dust"), 999.0}});
    check(pol.name == QStringLiteral("PM2.5")
              && pol.ratioToWho && *pol.ratioToWho > 3.9,
          "dominant pollutant by ratio");
    check(!dominantPollutant(QVariantMap{}).valueUgM3,
          "pollutant absent stays absent");
    check(!dominantPollutant(QVariantMap{
               {QStringLiteral("PM2.5"), -3.0}}).valueUgM3,
          "pollutant negative skipped");

    // Hourly outlooks (second batch) on a synthetic day.
    QVariantList day;
    for (int i = 0; i < 8; ++i) {
        QVariantMap h{
            {QStringLiteral("label"),
             QStringLiteral("%1:00").arg(10 + i, 2, 10,
                                         QLatin1Char('0'))},
            {QStringLiteral("temp"), 20.0 + i},       // warming
            {QStringLiteral("feels"), 20.0 + i},
            {QStringLiteral("humidity"), 40 + i * 5},
            {QStringLiteral("pressure"), 1010.0 + i},
            {QStringLiteral("cloud"), 90 - i * 10},
            {QStringLiteral("rain"), i == 2 ? 1.5 : 0.0},
            {QStringLiteral("showers"), 0.0},
            {QStringLiteral("snowfall"), 0.0},
            {QStringLiteral("cape"), i * 400.0},
            {QStringLiteral("freezingLevel"), 3000.0 - i * 100},
            {QStringLiteral("radiation"), i * 100.0},
            {QStringLiteral("precipProb"), 10},
            {QStringLiteral("wind"), 10.0},
            {QStringLiteral("uv"), 2.0},
            {QStringLiteral("code"), 1}};
        day << h;
    }
    TrendOutlook trend = tempTrendOutlook(day);
    checkNear(trend.delta3hC, 3.0, 1e-9, "trend delta3");
    checkNear(trend.delta6hC, 6.0, 1e-9, "trend delta6");
    checkEq(trend.word, QStringLiteral("Warming rapidly"),
            "trend word");
    check(tempTrendOutlook(QVariantList{}).word.isEmpty(),
          "trend empty no word");
    RangeOutlook hum = humidityOutlook(day);
    checkNear(hum.min, 40.0, 1e-9, "humidity outlook min");
    checkNear(hum.max, 75.0, 1e-9, "humidity outlook max");
    RangeOutlook pres = pressureOutlook(day);
    checkNear(pres.max, 1017.0, 1e-9, "pressure outlook max");
    check(!pressureOutlook(QVariantList{
               QVariantMap{{QStringLiteral("pressure"), 500.0}}}).max,
          "pressure outlook implausible skipped");
    RangeOutlook cloud = cloudOutlook(day);
    checkEq(cloud.minLabel, QStringLiteral("17:00"),
            "cloud clearest label");
    PrecipTypeOutlook pt = precipTypeOutlook(day);
    checkNear(pt.rainMm, 1.5, 1e-9, "precip type rain total");
    checkEq(pt.dominant, QStringLiteral("Rain"),
            "precip type dominant rain");
    check(pt.snowHours == 0, "precip type no snow hours");
    PrecipTypeOutlook snowPt = precipTypeOutlook(QVariantList{
        QVariantMap{{QStringLiteral("snowfall"), 4.0},
                    {QStringLiteral("rain"), 0.5}}});
    checkEq(snowPt.dominant, QStringLiteral("Snow"),
            "precip type dominant snow");
    check(!precipTypeOutlook(QVariantList{}).rainMm,
          "precip type absent stays absent");
    CapeOutlook cape = capeOutlook(day);
    checkNear(cape.peakJkg, 2800.0, 1e-9, "cape peak");
    checkEq(cape.category, QStringLiteral("Strong instability"),
            "cape outlook category");
    FreezingOutlook frz = freezingOutlook(day, 560.0);
    checkNear(frz.minM, 2300.0, 1e-9, "freezing min");
    check(frz.word.contains(QStringLiteral("well above")),
          "freezing well above place");
    check(freezingOutlook(day, 3200.0)
              .word.contains(QStringLiteral("at/below")),
          "freezing at/below high place");
    RadiationOutlook rad = radiationOutlook(day);
    checkNear(rad.peakWm2, 700.0, 1e-9, "radiation peak");
    checkNear(rad.totalWhM2, 2800.0, 1e-9, "radiation total");

    // Best outdoor window prefers the mild dry hours.
    QVariantList mixed{
        QVariantMap{{QStringLiteral("label"), QStringLiteral("09:00")},
                    {QStringLiteral("temp"), 21.0},
                    {QStringLiteral("feels"), 21.0},
                    {QStringLiteral("precipProb"), 0},
                    {QStringLiteral("wind"), 8.0}},
        QVariantMap{{QStringLiteral("label"), QStringLiteral("10:00")},
                    {QStringLiteral("temp"), 22.0},
                    {QStringLiteral("feels"), 22.0},
                    {QStringLiteral("precipProb"), 0},
                    {QStringLiteral("wind"), 8.0}},
        QVariantMap{{QStringLiteral("label"), QStringLiteral("11:00")},
                    {QStringLiteral("temp"), 35.0},
                    {QStringLiteral("feels"), 38.0},
                    {QStringLiteral("precipProb"), 90},
                    {QStringLiteral("code"), 95}}};
    OutdoorWindow win = bestOutdoorWindow(mixed);
    checkEq(win.fromLabel, QStringLiteral("09:00"),
            "outdoor window picks mild hours");
    check(win.score >= 85
              && win.word == QStringLiteral("Excellent"),
          "outdoor window excellent score");
    check(bestOutdoorWindow(QVariantList{}).score == -1,
          "outdoor window empty absent");

    // Clothing advice layers + extras.
    check(clothingAdvice(-15.0, 10.0, 0, 0)
              .contains(QStringLiteral("Heavy insulated")),
          "clothing arctic");
    check(clothingAdvice(18.0, 50.0, 80, 8)
              .contains(QStringLiteral("waterproof")),
          "clothing rain extra");
    check(clothingAdvice(18.0, 50.0, 80, 8)
              .contains(QStringLiteral("windproof")),
          "clothing wind extra");
    check(clothingAdvice(30.0, 5.0, 0, 9)
              .contains(QStringLiteral("sunscreen")),
          "clothing sun extra");
    check(clothingAdvice(nan, 0, 0, 0).isEmpty(),
          "clothing no feels no advice");

    // Week insights extension + comparison extension.
    WeekInsights wk = weekInsights(QVariantList{
        QVariantMap{{QStringLiteral("day"), QStringLiteral("Mon")},
                    {QStringLiteral("hi"), 30.0},
                    {QStringLiteral("lo"), 20.0},
                    {QStringLiteral("gustMax"), 70.0},
                    {QStringLiteral("sunshineHours"), 2.0},
                    {QStringLiteral("snowSum"), 1.5}},
        QVariantMap{{QStringLiteral("day"), QStringLiteral("Tue")},
                    {QStringLiteral("hi"), 28.0},
                    {QStringLiteral("lo"), 18.0},
                    {QStringLiteral("gustMax"), 30.0},
                    {QStringLiteral("sunshineHours"), 9.0},
                    {QStringLiteral("snowSum"), 0.5}}});
    checkEq(wk.windiestDay, QStringLiteral("Mon"), "week windiest");
    checkEq(wk.sunniestDay, QStringLiteral("Tue"), "week sunniest");
    checkNear(wk.totalSnowCm, 2.0, 1e-9, "week snow total");
    checkNear(wk.avgDiurnalC, 10.0, 1e-9, "week avg diurnal");
    QVariantList cmp = placeComparison(QVariantList{
        QVariantMap{{QStringLiteral("name"), QStringLiteral("A")},
                    {QStringLiteral("hasData"), true},
                    {QStringLiteral("temp"), 30.0},
                    {QStringLiteral("feels"), 33.0},
                    {QStringLiteral("humidity"), 55},
                    {QStringLiteral("uvMax"), 7.0}}}, 0);
    check(cmp.first().toMap().contains(QStringLiteral("feelsC"))
              && cmp.first().toMap().contains(
                     QStringLiteral("humidity"))
              && cmp.first().toMap().contains(QStringLiteral("uvMax")),
          "comparison feels/humidity/uv rows");

    std::printf("derived: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
