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

    // batch428: API/stored temperatures and wind are unbounded
    // finite doubles. A formula result that overflowed to
    // inf/NaN (or a singularity / below-absolute-zero input
    // giving a negative absolute humidity) is not a metric --
    // nullopt, so the backend omits it, never stores inf/NaN.
    check(!heatIndexC(1e308, 50.0), "heat index overflow omitted");
    check(!windChillC(-300.0, 30.0), "wind chill below absolute zero");
    check(!dewPointC(-237.7, 50.0), "dew point Magnus pole omitted");
    check(!dewPointC(1e308, 50.0), "dew point overflow omitted");
    check(!dewPointC(-300.0, 50.0), "dew point below absolute zero");
    check(!absoluteHumidityGm3(-243.5, 50.0),
          "abs humidity Magnus pole omitted");
    check(!absoluteHumidityGm3(-273.15, 50.0),
          "abs humidity absolute zero omitted");
    check(!absoluteHumidityGm3(-300.0, 50.0),
          "abs humidity below absolute zero");
    check(!absoluteHumidityGm3(1e308, 50.0),
          "abs humidity overflow omitted");
    checkEq(feelsLikeDriver(1e308, 50.0, 5.0), QString(),
            "driver overflow none");
    checkEq(feelsLikeDriver(-1e308, 50.0, 30.0), QString(),
            "driver chill overflow none");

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
    // batch848: sunset after local midnight (Reykjavik solstice
    // sunrise 02:55, sunset 00:04 next day; backend timeOf keeps
    // only HH:mm) is a real ~21 h day, not an inverted pair.
    check(daylightMinutes(QStringLiteral("02:55"),
                          QStringLiteral("00:04")) == 1269,
          "batch848 daylight sunset after midnight");
    checkEq(solarNoon(QStringLiteral("02:55"),
                      QStringLiteral("00:04")),
            QStringLiteral("13:29"), "batch848 solar noon after-midnight sunset");
    checkNear(sunProgress(23 * 60, QStringLiteral("02:55"),
                          QStringLiteral("00:04")),
              0.95, 0.01, "batch848 sun progress late evening");
    checkNear(sunProgress(2, QStringLiteral("02:55"),
                          QStringLiteral("00:04")),
              1.0, 0.01, "batch848 sun progress just before after-midnight sunset");
    checkNear(sunProgress(30, QStringLiteral("02:55"),
                          QStringLiteral("00:04")),
              0.0, 1e-9, "batch848 sun progress night gap clamped");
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
    // batch1113: second-batch formulas keep batch428's optional
    // contract -- Magnus poles / sub-absolute-zero / overflow
    // omit the metric, never inf or a below-absolute-zero value.
    check(!vapourPressureDeficitKpa(-240.0, 50.0),
          "batch1113 vpd below Magnus pole absent");
    check(!vapourPressureDeficitKpa(-300.0, 50.0),
          "batch1113 vpd sub-absolute-zero absent");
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
    check(!frostPointC(-250.0),
          "batch1113 frost point below Magnus pole absent");
    check(!frostPointC(-300.0),
          "batch1113 frost point sub-absolute-zero absent");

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
    check(!densityAltitudeM(1013.25, 1e308),
          "batch1113 density altitude overflow absent");
    check(!densityAltitudeM(1013.25, -300.0),
          "batch1113 density altitude sub-absolute-zero absent");

    // Diurnal range.
    checkNear(diurnalRangeC(34.0, 21.0), 13.0, 1e-9, "diurnal range");
    check(!diurnalRangeC(20.0, 25.0), "diurnal hi<lo absent");
    check(!diurnalRangeC(1e308, -1e308),
          "batch1113 diurnal overflow absent");
    check(!diurnalRangeC(-200.0, -300.0),
          "batch1113 diurnal sub-absolute-zero absent");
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

    // --- Third batch: activity / health / timing -----------------
    // Running: cool, dry, calm, no rain/UV scores near the top;
    // hot humid rain collapses it; missing core inputs absent.
    ActivityScore runGood = runningComfort(10.0, 45.0, 8.0, 0, 2);
    check(runGood.score >= 90
              && runGood.word == QStringLiteral("Excellent"),
          "running ideal excellent");
    check(runningComfort(34.0, 90.0, 30.0, 90, 10).score < 30,
          "running hot humid rain poor");
    check(runningComfort(10.0, 0.0, 8.0, 0, 2).score == -1,
          "running invalid humidity absent");
    check(runningComfort(nan, 50.0, 8.0, 0, 2).score == -1,
          "running NaN feels absent");
    // Unknown rain/UV (-1) is not penalised, like clothingAdvice.
    check(runningComfort(10.0, 45.0, 8.0, -1, -1).score
              == runGood.score,
          "running unknown prob/uv unpenalised");
    // Cycling punishes wind/gusts harder than running.
    check(cyclingComfort(16.0, 10.0, 20.0, 0).score >= 90,
          "cycling calm excellent");
    check(cyclingComfort(16.0, 45.0, 80.0, 0).score
              < runningComfort(16.0, 45.0, 45.0, 0, 2).score,
          "cycling wind penalty harder");
    check(cyclingComfort(16.0, -1.0, 20.0, 0).score == -1,
          "cycling negative wind absent");
    // Laundry: warm dry breeze dries; saturated calm rain does not.
    check(laundryDrying(28.0, 35.0, 18.0, 0, 10).score >= 85,
          "laundry hot dry windy excellent");
    check(laundryDrying(12.0, 95.0, 2.0, 90, 100).score < 30,
          "laundry damp calm rain poor");
    check(laundryDrying(28.0, 0.0, 18.0, 0, 10).score == -1,
          "laundry invalid humidity absent");
    // Stargazing: clear dark night beats overcast full moon;
    // fewer than two night cloud hours stays absent.
    auto nightHour = [](double cloud, bool isDay) {
        return QVariantMap{
            {QStringLiteral("label"), QStringLiteral("23:00")},
            {QStringLiteral("cloud"), cloud},
            {QStringLiteral("humidity"), 50},
            {QStringLiteral("visibilityKm"), 20.0},
            {QStringLiteral("isDay"), isDay}};
    };
    QVariantList clearNight{nightHour(0, false), nightHour(5, false),
                            nightHour(0, true)};
    QVariantList greyNight{nightHour(95, false), nightHour(100, false)};
    check(stargazingOutlook(clearNight, 5).score >= 85,
          "stargazing clear dark excellent");
    check(stargazingOutlook(greyNight, 100).score < 20,
          "stargazing overcast full moon poor");
    check(stargazingOutlook(
              QVariantList{nightHour(0, false), nightHour(0, true)},
              5).score == -1,
          "stargazing one night hour absent");
    check(stargazingOutlook(QVariantList{}, 5).score == -1,
          "stargazing empty absent");
    // Driving risk bands + honest absence.
    checkEq(drivingRiskWord(20.0, 0.0, 20.0, 0),
            QStringLiteral("Good driving conditions"),
            "driving good");
    checkEq(drivingRiskWord(0.1, 0.0, 10.0, 45),
            QStringLiteral("Hazardous driving conditions"),
            "driving dense fog hazardous");
    checkEq(drivingRiskWord(-1, -1, -1, 96),
            QStringLiteral("Hazardous driving conditions"),
            "driving hail code hazardous");
    checkEq(drivingRiskWord(2.0, 0.0, 10.0, 3),
            QStringLiteral("Fair driving conditions"),
            "driving low visibility fair");
    check(drivingRiskWord(-1, -1, -1, -1).isEmpty(),
          "driving nothing reported absent");
    // Gardening advice priority: frost > heat > watering > rain.
    auto gardenDay = [](double hi, double lo, double et0,
                        double precip) {
        return QVariantMap{{QStringLiteral("hi"), hi},
                           {QStringLiteral("lo"), lo},
                           {QStringLiteral("et0"), et0},
                           {QStringLiteral("precipSum"), precip}};
    };
    check(gardeningAdvice(QVariantList{gardenDay(8, -1, 1, 0)})
              .contains(QStringLiteral("Frost")),
          "garden frost");
    check(gardeningAdvice(QVariantList{gardenDay(38, 24, 6, 0)})
              .contains(QStringLiteral("Heat stress")),
          "garden heat");
    check(gardeningAdvice(QVariantList{gardenDay(30, 18, 6, 0)})
              .contains(QStringLiteral("water deeply")),
          "garden watering");
    check(gardeningAdvice(QVariantList{gardenDay(24, 15, 2, 15)})
              .contains(QStringLiteral("hold off watering")),
          "garden rain");
    check(gardeningAdvice(QVariantList{}).isEmpty(),
          "garden empty absent");
    // Health bands.
    check(heatHealthCategory(24.0)
              .startsWith(QStringLiteral("Low")),
          "heat health low");
    check(heatHealthCategory(35.0)
              .startsWith(QStringLiteral("Extreme caution")),
          "heat health extreme caution");
    check(heatHealthCategory(45.0)
              .startsWith(QStringLiteral("Danger")),
          "heat health danger");
    check(heatHealthCategory(nan).isEmpty(), "heat health NaN absent");
    check(coldStressCategory(2.0).startsWith(QStringLiteral("Low")),
          "cold stress low");
    check(coldStressCategory(-22.0)
              .startsWith(QStringLiteral("High cold risk")),
          "cold stress high");
    check(coldStressCategory(-45.0)
              .startsWith(QStringLiteral("Extreme")),
          "cold stress extreme");
    checkEq(windChillCategory(-5.0), QStringLiteral("Cold"),
            "wind chill cold");
    checkEq(windChillCategory(-22.0),
            QStringLiteral("Bitterly cold"), "wind chill bitter");
    check(windChillCategory(3.0).isEmpty(),
          "wind chill warm unnamed");
    checkEq(humidityComfortBand(25.0), QStringLiteral("Dry"),
            "humidity dry");
    checkEq(humidityComfortBand(45.0),
            QStringLiteral("Comfortable"), "humidity comfortable");
    checkEq(humidityComfortBand(85.0),
            QStringLiteral("Very humid"), "humidity very humid");
    check(humidityComfortBand(101.0).isEmpty(),
          "humidity invalid absent");
    // Pressure rate.
    checkNear(pressureRateHpaPerHour(3.0), 1.0, 1e-9,
              "pressure rate 3hPa/3h");
    checkEq(pressureRateWord(3.0), QStringLiteral("Rising rapidly"),
            "pressure rising rapidly");
    checkEq(pressureRateWord(-1.5), QStringLiteral("Falling"),
            "pressure falling");
    checkEq(pressureRateWord(0.1), QStringLiteral("Steady"),
            "pressure steady");
    check(pressureRateWord(nan).isEmpty(), "pressure rate NaN absent");
    // UV burn estimate.
    check(uvBurnMinutes(10.0).value_or(-1) == 20, "uv burn 10");
    check(uvBurnMinutes(1.0).value_or(-1) == 200, "uv burn 1");
    check(!uvBurnMinutes(0.5), "uv burn below 1 absent");
    check(!uvBurnMinutes(-1.0), "uv burn missing absent");
    // Sun countdown.
    checkEq(sunCountdownWord(5 * 60, QStringLiteral("06:30"),
                             QStringLiteral("18:45")),
            QStringLiteral("Sunrise in 1 h 30 min"),
            "countdown to sunrise");
    checkEq(sunCountdownWord(17 * 60, QStringLiteral("06:30"),
                             QStringLiteral("18:45")),
            QStringLiteral("Sunset in 1 h 45 min"),
            "countdown to sunset");
    checkEq(sunCountdownWord(23 * 60, QStringLiteral("06:30"),
                             QStringLiteral("18:45")),
            QStringLiteral("Sunrise tomorrow in 7 h 30 min"),
            "countdown tomorrow");
    check(sunCountdownWord(600, QStringLiteral(""), QStringLiteral(""))
              .isEmpty(),
          "countdown invalid absent");
    // batch848: after-midnight sunset countdown, both sides of 00:00.
    checkEq(sunCountdownWord(23 * 60, QStringLiteral("02:55"),
                             QStringLiteral("00:04")),
            QStringLiteral("Sunset in 1 h 4 min"),
            "batch848 countdown evening to after-midnight sunset");
    checkEq(sunCountdownWord(2, QStringLiteral("02:55"),
                             QStringLiteral("00:04")),
            QStringLiteral("Sunset in 2 min"),
            "batch848 countdown past midnight still daylight");
    checkEq(sunCountdownWord(30, QStringLiteral("02:55"),
                             QStringLiteral("00:04")),
            QStringLiteral("Sunrise in 2 h 25 min"),
            "batch848 countdown night gap to sunrise");
    // Moon illumination trend: waxing before full, waning after.
    check(moonIlluminationTrend(7.0)
              .startsWith(QStringLiteral("Waxing")),
          "moon waxing");
    check(moonIlluminationTrend(7.0).contains(QStringLiteral("+")),
          "moon waxing gains light");
    check(moonIlluminationTrend(22.0)
              .startsWith(QStringLiteral("Waning")),
          "moon waning");
    check(moonIlluminationTrend(40.0).isEmpty(),
          "moon trend invalid age absent");
    // Rain stop + longest dry window; unknown hours are not dry.
    auto wetHour = [](const char* label, double precip, int prob) {
        return QVariantMap{
            {QStringLiteral("label"), QString::fromLatin1(label)},
            {QStringLiteral("precip"), precip},
            {QStringLiteral("precipProb"), prob}};
    };
    QVariantList rainThenDry{wetHour("Now", 1.2, 90),
                             wetHour("15:00", 0.4, 70),
                             wetHour("16:00", 0.0, 10),
                             wetHour("17:00", 0.0, 5),
                             wetHour("18:00", 0.0, 0),
                             wetHour("19:00", 0.8, 80)};
    RainStop stop = rainStopOutlook(rainThenDry);
    check(stop.currentlyWet && stop.inHours == 2
              && stop.label == QStringLiteral("16:00"),
          "rain stops at first dry hour");
    check(!rainStopOutlook(QVariantList{wetHour("Now", 0, 0)})
               .currentlyWet,
          "rain stop dry now");
    RainStop never = rainStopOutlook(
        QVariantList{wetHour("Now", 1, 90), wetHour("15:00", 1, 90)});
    check(never.currentlyWet && never.inHours == -1,
          "rain never stops in window");
    DryWindow dry = longestDryWindow(rainThenDry);
    check(dry.hours == 3 && dry.fromLabel == QStringLiteral("16:00")
              && dry.untilLabel == QStringLiteral("18:00"),
          "longest dry window");
    QVariantList unknownGap{
        wetHour("Now", 0, 0),
        QVariantMap{{QStringLiteral("label"),
                     QStringLiteral("15:00")}},
        wetHour("16:00", 0, 0), wetHour("17:00", 0, 0)};
    check(longestDryWindow(unknownGap).hours == 2,
          "unknown hour breaks dry run");
    // Early-morning dew/frost.
    auto morningHour = [](const char* label, double temp,
                          double dew) {
        return QVariantMap{
            {QStringLiteral("label"), QString::fromLatin1(label)},
            {QStringLiteral("temp"), temp},
            {QStringLiteral("dewPoint"), dew}};
    };
    MorningOutlook frosty = morningDewFrostOutlook(QVariantList{
        morningHour("22:00", 4.0, 0.0), morningHour("05:00", -1.0, -2.0),
        morningHour("06:00", 0.5, -1.0)});
    checkNear(frosty.minTempC, -1.0, 1e-9, "morning min temp");
    check(frosty.word.contains(QStringLiteral("Frost likely")),
          "morning frost likely");
    check(morningDewFrostOutlook(QVariantList{
              morningHour("05:00", 9.0, 8.0)})
              .word.contains(QStringLiteral("Heavy dew")),
          "morning heavy dew");
    check(!morningDewFrostOutlook(QVariantList{
               morningHour("22:00", 4.0, 0.0)})
               .minTempC,
          "morning no early hours absent");
    // Weekend: 2026-12-19 is a Saturday, 20th Sunday.
    auto dailyDay = [](const char* date, double hi, double lo,
                       int prob, double precip) {
        return QVariantMap{
            {QStringLiteral("date"), QString::fromLatin1(date)},
            {QStringLiteral("hi"), hi}, {QStringLiteral("lo"), lo},
            {QStringLiteral("precipProb"), prob},
            {QStringLiteral("precipSum"), precip}};
    };
    WeekendOutlook wknd = weekendOutlook(QVariantList{
        dailyDay("2026-12-18", 30, 20, 10, 0),
        dailyDay("2026-12-19", 32, 22, 10, 0),
        dailyDay("2026-12-20", 34, 24, 20, 0),
        dailyDay("2026-12-21", 28, 18, 90, 20)});
    check(wknd.days == 2 && wknd.label.contains(QStringLiteral("Sat")),
          "weekend sat-sun found");
    checkNear(wknd.avgHiC, 33.0, 1e-9, "weekend avg hi");
    check(wknd.maxPrecipProb == 20, "weekend peak prob");
    checkEq(wknd.word, QStringLiteral("Dry weekend likely"),
            "weekend dry word");
    check(weekendOutlook(QVariantList{
              dailyDay("2026-12-19", 30, 20, 90, 15)})
              .word == QStringLiteral("Wet weekend likely"),
          "weekend wet word");
    check(weekendOutlook(QVariantList{
              dailyDay("2026-12-21", 30, 20, 10, 0)})
              .days == 0,
          "weekend none in forecast");
    // Daylight change + warm rank.
    QVariantList twoDays{
        QVariantMap{{QStringLiteral("hi"), 32.0},
                    {QStringLiteral("daylightHours"), 11.0}},
        QVariantMap{{QStringLiteral("hi"), 30.0},
                    {QStringLiteral("daylightHours"), 11.05}},
        QVariantMap{{QStringLiteral("hi"), 35.0}}};
    check(daylightChangeMinutes(twoDays).value_or(999) == 3,
          "daylight gains 3 min");
    check(!daylightChangeMinutes(QVariantList{twoDays.first()}),
          "daylight change one day absent");
    WarmRank rank = todayWarmRank(twoDays);
    check(rank.rank == 2 && rank.total == 3, "today warm rank");
    check(todayWarmRank(QVariantList{}).rank == 0,
          "warm rank empty absent");


    // --- Depth batch 4 ---
    auto fb = feelsLikeBreakdown(30, 34, 80, 5);
    checkNear(fb.deltaC, 4.0, 1e-9, "feels delta");
    check(fb.explain.contains(QStringLiteral("Humidity")), "feels humidity explain");
    check(feelsLikeBreakdown(5, 0, 50, 40).explain.contains(QStringLiteral("Wind")), "feels wind explain");
    check(!feelsLikeBreakdown(nan, 0, 50, 10).deltaC, "feels NaN absent");
    QVariantList windHours;
    for (int i=0;i<6;i++) windHours<<QVariantMap{{QStringLiteral("windDir"),270.0}};
    for (int i=0;i<2;i++) windHours<<QVariantMap{{QStringLiteral("windDir"),0.0}};
    auto wd = windDirectionDistribution(windHours);
    checkEq(wd.dominant, QStringLiteral("W"), "wind dist dominant");
    check(wd.sharePct==75, "wind dist share");
    check(windDirectionDistribution(QVariantList{}).dominant.isEmpty(), "wind dist absent");
    QVariantList precipHours{
        QVariantMap{{QStringLiteral("label"),QStringLiteral("14:00")},{QStringLiteral("rain"),1.0},{QStringLiteral("showers"),0.0},{QStringLiteral("snowfall"),0.0}},
        QVariantMap{{QStringLiteral("label"),QStringLiteral("15:00")},{QStringLiteral("rain"),2.0}},
        QVariantMap{{QStringLiteral("label"),QStringLiteral("18:00")},{QStringLiteral("snowfall"),1.0}}};
    checkEq(precipTypeTimeline(precipHours), QStringLiteral("14:00 rain · 18:00 snow"), "precip timeline");
    check(precipTypeTimeline(QVariantList{QVariantMap{{QStringLiteral("rain"),0.0}}}).contains(QStringLiteral("Dry")), "precip timeline dry");
    check(precipTypeTimeline(QVariantList{QVariantMap{}}).isEmpty(), "precip timeline absent");
    auto si = snowIceOutlook(QVariantList{
        QVariantMap{{QStringLiteral("temp"),0.0},{QStringLiteral("precip"),1.0},{QStringLiteral("snowfall"),2.0},{QStringLiteral("snowDepthCm"),8.0},{QStringLiteral("code"),66}}});
    check(si.icyHours==1 && si.word.contains(QStringLiteral("Ice risk")), "snow ice risk");
    checkNear(si.depthCm, 8.0, 1e-9, "snow depth");
    check(snowIceOutlook(QVariantList{}).word.isEmpty(), "snow ice absent");
    auto storm = thunderstormOutlook(QVariantList{
        QVariantMap{{QStringLiteral("cape"),3000.0},{QStringLiteral("code"),95},{QStringLiteral("precipProb"),80},{QStringLiteral("precip"),6.0}}});
    checkEq(storm.risk, QStringLiteral("High"), "storm high");
    check(thunderstormOutlook(QVariantList{QVariantMap{}}).risk.isEmpty(), "storm absent");
    checkEq(thunderstormOutlook(QVariantList{QVariantMap{{QStringLiteral("cape"),100.0}}}).risk,
            QStringLiteral("Minimal"), "storm minimal");
    auto fogR = fogRefinedOutlook(QVariantList{
        QVariantMap{{QStringLiteral("visibilityKm"),0.5}},
        QVariantMap{{QStringLiteral("visibilityKm"),3.0}},
        QVariantMap{{QStringLiteral("visibilityKm"),10.0}}});
    check(fogR.denseHours==1 && fogR.lowVisHours==2, "fog refined hours");
    check(fogRefinedOutlook(QVariantList{}).advice.isEmpty(), "fog refined absent");
    check(aqiHealthAdvice(40).contains(QStringLiteral("good")), "aqi advice good");
    check(aqiHealthAdvice(180).contains(QStringLiteral("Unhealthy")), "aqi advice unhealthy");
    check(aqiHealthAdvice(-1).isEmpty(), "aqi advice absent");
    auto uvR = uvRefinedOutlook(QVariantList{
        QVariantMap{{QStringLiteral("uv"),4.0}}, QVariantMap{{QStringLiteral("uv"),7.0}},
        QVariantMap{{QStringLiteral("uv"),9.0}}, QVariantMap{{QStringLiteral("uv"),1.0}}});
    check(uvR.hours3==3 && uvR.hours6==2 && uvR.hours8==1 && uvR.longestStretch3==3, "uv refined counts");
    check(uvRefinedOutlook(QVariantList{}).advice.isEmpty(), "uv refined absent");
    QVariantList anomDays;
    for (double hi : {35.0,30.0,30.0,30.0}) anomDays<<QVariantMap{{QStringLiteral("hi"),hi},{QStringLiteral("lo"),20.0},{QStringLiteral("day"),QStringLiteral("D")},{QStringLiteral("precipSum"),0.0}};
    auto anom = temperatureAnomaly(anomDays);
    checkNear(anom.deltaC, 5.0, 1e-9, "temp anomaly delta");
    check(!temperatureAnomaly(QVariantList{anomDays.first()}).deltaC, "anomaly absent");
    check(forecastExtremesText(anomDays).contains(QStringLiteral("not records")), "extremes labelled");
    check(forecastExtremesText(QVariantList{}).isEmpty(), "extremes absent");
    auto commute = commuteOutlook(QVariantList{
        QVariantMap{{QStringLiteral("hour"),8},{QStringLiteral("temp"),20.0},{QStringLiteral("precipProb"),80},{QStringLiteral("gust"),30.0}},
        QVariantMap{{QStringLiteral("hour"),18},{QStringLiteral("temp"),25.0},{QStringLiteral("precipProb"),10},{QStringLiteral("gust"),20.0}}});
    check(commute.morning.contains(QStringLiteral("wet commute")), "commute morning wet");
    check(commute.evening.contains(QStringLiteral("mostly dry")), "commute evening dry");
    check(commuteOutlook(QVariantList{}).morning.isEmpty(), "commute absent");
    check(petCareHint(34,50,0,5).contains(QStringLiteral("heat risk")), "pet heat");
    check(petCareHint(nan,50,0,5).isEmpty(), "pet absent");
    check(plantCareHint(QVariantList{QVariantMap{{QStringLiteral("lo"),0.0},{QStringLiteral("hi"),10.0}}}).contains(QStringLiteral("frost")), "plant frost");
    check(plantCareHint(QVariantList{}).isEmpty(), "plant absent");
    checkNear(solarKwhPerKwp(5000), 4.0, 1e-9, "solar estimate");
    check(!solarKwhPerKwp(0), "solar absent zero");
    check(clothingLayers(2,40,80).contains(QStringLiteral("waterproof")), "layers cold wet");
    check(clothingLayers(nan,0,0).isEmpty(), "layers absent");
    check(umbrellaAdvice(80,6,50).contains(QStringLiteral("sturdy")), "umbrella gusty");
    check(umbrellaAdvice(10,0,10).contains(QStringLiteral("Leave")), "umbrella leave");
    check(umbrellaAdvice(-1,0,10).isEmpty(), "umbrella absent");
    // comparison deltas
    QVariantList cmpPlaces{
        QVariantMap{{QStringLiteral("name"),QStringLiteral("A")},{QStringLiteral("hasData"),true},{QStringLiteral("temp"),30.0},{QStringLiteral("feels"),32.0},{QStringLiteral("humidity"),60},{QStringLiteral("wind"),10.0},{QStringLiteral("aqi"),50},{QStringLiteral("precipPeakProb"),20}},
        QVariantMap{{QStringLiteral("name"),QStringLiteral("B")},{QStringLiteral("hasData"),true},{QStringLiteral("temp"),25.0},{QStringLiteral("feels"),24.0},{QStringLiteral("humidity"),40},{QStringLiteral("wind"),20.0},{QStringLiteral("aqi"),80},{QStringLiteral("precipPeakProb"),60}}};
    QVariantList cmp4 = placeComparison(cmpPlaces, 0);
    QVariantMap rowB = cmp4.at(1).toMap();
    checkNear(rowB.value(QStringLiteral("feelsDeltaC")).toDouble(), -8.0, 1e-9, "comparison feels delta");
    check(rowB.value(QStringLiteral("aqiDelta")).toDouble()==30.0, "comparison aqi delta");
    check(!cmp4.at(0).toMap().contains(QStringLiteral("feelsDeltaC")), "comparison selected no delta");

    std::printf("derived: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
