// Harness for src/summary.* — the Copy Weather Summary text must
// match the on-screen units/rounding, label stale data and alert
// provenance honestly, omit fields the API never reported (never
// invent zeros), and refuse to summarise a place with no forecast.
#include "summary.h"
#include <QCoreApplication>
#include <QVariantList>
#include <QVariantMap>
#include <cmath>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static void checkHas(const QString& text, const QString& needle,
                     const char* what) {
    checks++;
    if (!text.contains(needle)) {
        failures++;
        std::printf("FAIL: %s\n  missing: %s\n  in:\n%s\n", what,
                    qPrintable(needle), qPrintable(text));
    }
}
static void checkLacks(const QString& text, const QString& needle,
                       const char* what) {
    checks++;
    if (text.contains(needle)) {
        failures++;
        std::printf("FAIL: %s\n  unexpected: %s\n  in:\n%s\n", what,
                    qPrintable(needle), qPrintable(text));
    }
}

using namespace weathersummary;

// A place map shaped exactly like the backend stores it (metric).
static QVariantMap pune() {
    return QVariantMap{
        {QStringLiteral("name"), QStringLiteral("Pune")},
        {QStringLiteral("region"),
         QStringLiteral("Maharashtra, India")},
        {QStringLiteral("hasData"), true},
        {QStringLiteral("stale"), false},
        {QStringLiteral("temp"), 31.4},
        {QStringLiteral("feels"), 33.6},
        {QStringLiteral("hi"), 34.2},
        {QStringLiteral("lo"), 21.5},
        {QStringLiteral("condition"), QStringLiteral("Partly cloudy")},
        {QStringLiteral("wind"), 14.0},
        {QStringLiteral("gusts"), 29.0},
        {QStringLiteral("windCompass"), QStringLiteral("NW")},
        {QStringLiteral("humidity"), 41},
        {QStringLiteral("pressure"), 1013.25},
        {QStringLiteral("precip"), 0.0},
        {QStringLiteral("uvMax"), 7.3},
        {QStringLiteral("aqi"), 86},
        {QStringLiteral("sunrise"), QStringLiteral("06:58")},
        {QStringLiteral("sunset"), QStringLiteral("18:12")},
        {QStringLiteral("updated"),
         QStringLiteral("2026-12-19 09:15")},
        {QStringLiteral("hourly"), QVariantList{
            QVariantMap{{QStringLiteral("label"), QStringLiteral("Now")},
                        {QStringLiteral("temp"), 31.4},
                        {QStringLiteral("precipProb"), 0}},
            QVariantMap{{QStringLiteral("label"), QStringLiteral("10 AM")},
                        {QStringLiteral("temp"), 32.1},
                        {QStringLiteral("precipProb"), 40}}}},
        {QStringLiteral("daily"), QVariantList{
            QVariantMap{{QStringLiteral("day"), QStringLiteral("Today")}},
            QVariantMap{{QStringLiteral("day"), QStringLiteral("Sun")},
                        {QStringLiteral("condition"),
                         QStringLiteral("Light rain")},
                        {QStringLiteral("hi"), 29.0},
                        {QStringLiteral("lo"), 20.4},
                        {QStringLiteral("precipProb"), 70}}}}};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // No forecast -> no summary (never invented weather).
    check(summaryText(QVariantMap{}, false).isEmpty(),
          "empty place yields empty summary");
    {
        QVariantMap p = pune();
        p[QStringLiteral("hasData")] = false;
        check(summaryText(p, false).isEmpty(),
              "hasData=false yields empty summary");
        p = pune();
        p.remove(QStringLiteral("temp"));
        check(summaryText(p, false).isEmpty(),
              "missing temp yields empty summary");
        p = pune();
        p[QStringLiteral("temp")] = std::nan("");
        check(summaryText(p, false).isEmpty(),
              "NaN temp yields empty summary");
    }

    // Metric summary: title, now line, details, hours, tomorrow,
    // provenance — with the same rounding as the UI.
    {
        QString s = summaryText(pune(), false);
        checkHas(s, QStringLiteral("Pune (Maharashtra, India)"),
                 "title carries region");
        checkHas(s, QStringLiteral(
                        "Partly cloudy, 31°C (feels like 34°C) "
                        "· H 34°C / L 22°C"),
                 "now line in Celsius");
        checkHas(s, QStringLiteral(
                        "Wind 14 km/h from NW, gusts 29 km/h"),
                 "wind line metric");
        checkHas(s, QStringLiteral("Humidity 41%"), "humidity shown");
        checkHas(s, QStringLiteral("Pressure 1013 hPa"),
                 "pressure shown in hPa by default");
        checkHas(s, QStringLiteral("Precipitation 0.0 mm last hour"),
                 "reported zero precip is shown, not dropped");
        checkHas(s, QStringLiteral("UV max 7.3"), "UV shown");
        checkHas(s, QStringLiteral("US AQI 86"), "AQI shown");
        checkHas(s, QStringLiteral(
                        "Sunrise 06:58, sunset 18:12 (place local)"),
                 "sun times labelled place-local");
        checkHas(s, QStringLiteral(
                        "Next hours: Now 31°C · 10 AM 32°C 40% precip"),
                 "hourly strip, zero precip chance omitted");
        checkHas(s, QStringLiteral(
                        "Tomorrow (Sun) · Light rain · H 29°C / L 20°C "
                        "· 70% precip"),
                 "tomorrow line");
        checkHas(s, QStringLiteral(
                        "Updated 2026-12-19 09:15 · Source: Open-Meteo"),
                 "fresh provenance footer");
        checkLacks(s, QStringLiteral("Stale"), "fresh data not stale");
        checkLacks(s, QStringLiteral("Alert"), "no alerts, no alert line");
    }

    // Imperial: every temperature and wind speed converts.
    {
        QString s = summaryText(pune(), true);
        checkHas(s, QStringLiteral("89°F (feels like 92°F)"),
                 "now line in Fahrenheit");
        checkHas(s, QStringLiteral("H 94°F / L 71°F"),
                 "range in Fahrenheit");
        checkHas(s, QStringLiteral("Wind 9 mph from NW, gusts 18 mph"),
                 "wind in mph");
        checkLacks(s, QStringLiteral("°C"), "no Celsius left behind");
        checkLacks(s, QStringLiteral("km/h"), "no km/h left behind");
    }

    // Wind/pressure units are independent of the temperature
    // toggle, in both directions.
    {
        QString s = summaryText(pune(), false,
                                weatherunits::WindUnit::Knots,
                                weatherunits::PressureUnit::InHg,
                                weatherunits::PrecipUnit::Mm,
                                weatherunits::DistanceUnit::Km);
        checkHas(s, QStringLiteral("Wind 8 kn from NW, gusts 16 kn"),
                 "knots with Celsius");
        checkHas(s, QStringLiteral("Pressure 29.92 inHg"),
                 "inHg with Celsius");
        checkHas(s, QStringLiteral("31°C"), "still Celsius");
        s = summaryText(pune(), true, weatherunits::WindUnit::Kmh,
                        weatherunits::PressureUnit::MmHg,
                        weatherunits::PrecipUnit::Mm,
                        weatherunits::DistanceUnit::Km);
        checkHas(s, QStringLiteral("Wind 14 km/h from NW"),
                 "km/h kept with Fahrenheit");
        checkHas(s, QStringLiteral("Pressure 760 mmHg"),
                 "mmHg with Fahrenheit");
        checkLacks(s, QStringLiteral("mph"), "no mph forced by °F");
        s = summaryText(pune(), false, weatherunits::WindUnit::Ms,
                        weatherunits::PressureUnit::Hpa,
                        weatherunits::PrecipUnit::Mm,
                        weatherunits::DistanceUnit::Km);
        checkHas(s, QStringLiteral("Wind 3.9 m/s from NW, gusts 8.1 m/s"),
                 "m/s one decimal");
    }


    // Precipitation/visibility follow their own choices too, and
    // a visibility the API omitted stays out (never zero-filled).
    {
        QVariantMap p = pune();
        p[QStringLiteral("precip")] = 2.54;
        p[QStringLiteral("visibility")] = 16.09344;
        QString s = summaryText(p, false, weatherunits::WindUnit::Kmh,
                                weatherunits::PressureUnit::Hpa,
                                weatherunits::PrecipUnit::Inch,
                                weatherunits::DistanceUnit::Mi);
        checkHas(s, QStringLiteral("Precipitation 0.10 in last hour"),
                 "precip inches");
        checkHas(s, QStringLiteral("Visibility 10.0 mi"),
                 "visibility miles");
        checkLacks(s, QStringLiteral(" mm "), "no mm left behind");
        s = summaryText(p, true);
        checkHas(s, QStringLiteral("Precipitation 2.5 mm last hour"),
                 "precip stays mm without a stored choice");
        checkHas(s, QStringLiteral("Visibility 16.1 km"),
                 "visibility stays km without a stored choice");
        p[QStringLiteral("visibility")] = -1.0;
        s = summaryText(p, false);
        checkLacks(s, QStringLiteral("Visibility"),
                   "unreported visibility omitted");
    }

    // Nickname leads, geocoded name + region stay; current-location
    // places say so.
    {
        QVariantMap p = pune();
        p[QStringLiteral("nickname")] = QStringLiteral("Home");
        p[QStringLiteral("isCurrentLocation")] = true;
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral(
                        "Home (Pune, Maharashtra, India) "
                        "· current location"),
                 "nickname title keeps geocoded name");
    }

    // Stale snapshot is labelled with its fetch time.
    {
        QVariantMap p = pune();
        p[QStringLiteral("stale")] = true;
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral(
                        "Stale — last fetched 2026-12-19 09:15"),
                 "stale footer");
        checkLacks(s, QStringLiteral("Updated "),
                   "stale data never called updated");
    }

    // Omitted optional fields are left out, not zero-filled; a
    // minimal place still summarises.
    {
        QVariantMap p{
            {QStringLiteral("name"), QStringLiteral("Oslo")},
            {QStringLiteral("hasData"), true},
            {QStringLiteral("temp"), -2.4},
            {QStringLiteral("condition"), QStringLiteral("Snow")}};
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("Oslo\nSnow, -2°C"),
                 "minimal summary");
        checkLacks(s, QStringLiteral("Wind"), "no invented wind");
        checkLacks(s, QStringLiteral("Pressure"),
                   "no invented pressure");
        checkLacks(s, QStringLiteral("Humidity"),
                   "no invented humidity");
        checkLacks(s, QStringLiteral("feels like"),
                   "no invented feels-like");
        checkLacks(s, QStringLiteral("Next hours"),
                   "no invented hours");
        checkLacks(s, QStringLiteral("Tomorrow"),
                   "no invented tomorrow");
        checkHas(s, QStringLiteral("Source: Open-Meteo"),
                 "source still credited");
    }
    {
        // Null (JSON-restored omission) and NaN optionals drop out.
        QVariantMap p = pune();
        p[QStringLiteral("aqi")] = QVariant();
        p[QStringLiteral("uvMax")] = std::nan("");
        p.remove(QStringLiteral("sunrise"));
        QString s = summaryText(p, false);
        checkLacks(s, QStringLiteral("AQI"), "null AQI omitted");
        checkLacks(s, QStringLiteral("UV max"), "NaN UV omitted");
        checkLacks(s, QStringLiteral("Sunrise"),
                   "half a sun pair omitted");
        checkLacks(s, QStringLiteral("nan"), "no nan text leaks");
    }

    // Alerts: severity + official/derived labelling; the footer
    // credits NWS only when an official alert is present.
    {
        QVariantMap p = pune();
        p[QStringLiteral("alerts")] = QVariantList{
            QVariantMap{
                {QStringLiteral("severity"), QStringLiteral("warning")},
                {QStringLiteral("title"),
                 QStringLiteral("Heat Advisory")},
                {QStringLiteral("when"), QStringLiteral("Today")},
                {QStringLiteral("official"), true}},
            QVariantMap{
                {QStringLiteral("severity"), QStringLiteral("severe")},
                {QStringLiteral("title"),
                 QStringLiteral("Thunderstorm with hail")},
                {QStringLiteral("when"), QStringLiteral("14:00")},
                {QStringLiteral("official"), false}}};
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral(
                        "Alert (Warning, official): Heat Advisory "
                        "· Today"),
                 "official alert labelled");
        checkHas(s, QStringLiteral(
                        "Alert (Severe, derived, not official): "
                        "Thunderstorm with hail · 14:00"),
                 "derived alert labelled not official");
        checkHas(s, QStringLiteral(
                        "official alerts: National Weather Service"),
                 "NWS credited in footer");
    }
    {
        QVariantMap p = pune();
        p[QStringLiteral("alerts")] = QVariantList{QVariantMap{
            {QStringLiteral("severity"), QStringLiteral("watch")},
            {QStringLiteral("title"), QStringLiteral("Fog expected")},
            {QStringLiteral("official"), false}}};
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("Alert (Watch, derived"),
                 "derived-only alert line");
        checkLacks(s, QStringLiteral("National Weather Service"),
                   "NWS not credited without official alerts");
    }

    // Hourly strip caps at six entries and skips malformed ones.
    {
        QVariantMap p = pune();
        QVariantList hours;
        hours << QVariantMap{{QStringLiteral("label"),
                              QStringLiteral("bad")}};
        for (int i = 0; i < 9; ++i)
            hours << QVariantMap{
                {QStringLiteral("label"),
                 QStringLiteral("H%1").arg(i)},
                {QStringLiteral("temp"), 20.0 + i}};
        p[QStringLiteral("hourly")] = hours;
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("H5 25°C"), "sixth hour included");
        checkLacks(s, QStringLiteral("H6"), "seventh hour capped");
        checkLacks(s, QStringLiteral("bad"), "malformed hour skipped");
    }

    // Derived fields: comfort, Beaufort, trend, daylight, outlook,
    // AQI/UV categories and cache age — only when present.
    {
        QVariantMap p = pune();
        p[QStringLiteral("heatIndex")] = 38.2;
        p[QStringLiteral("wetBulb")] = 24.1;
        p[QStringLiteral("beaufort")] = 3;
        p[QStringLiteral("beaufortLabel")] =
            QStringLiteral("Gentle breeze");
        p[QStringLiteral("pressure")] = 1008.0;
        p[QStringLiteral("pressureTrendWord")] =
            QStringLiteral("Falling");
        p[QStringLiteral("daylightMinutes")] = 674;
        p[QStringLiteral("solarNoon")] = QStringLiteral("12:35");
        p[QStringLiteral("precipNext24Mm")] = 3.5;
        p[QStringLiteral("precipPeakProb")] = 80;
        p[QStringLiteral("precipPeakLabel")] = QStringLiteral("15:00");
        p[QStringLiteral("precipFirstLikely")] =
            QStringLiteral("15:00");
        p[QStringLiteral("fetchedAt")] = double(1800000000 - 7200);
        QString s = summaryText(p, false,
                                weatherunits::WindUnit::Kmh,
                                weatherunits::PressureUnit::Hpa,
                                weatherunits::PrecipUnit::Mm,
                                weatherunits::DistanceUnit::Km,
                                1800000000);
        checkHas(s, QStringLiteral("Heat index 38°C"), "heat index line");
        checkHas(s, QStringLiteral("Wet-bulb 24°C"), "wet-bulb line");
        checkHas(s, QStringLiteral("Beaufort 3, gentle breeze"),
                 "beaufort line");
        checkHas(s, QStringLiteral("(falling, 3 h)"), "pressure trend");
        checkHas(s, QStringLiteral("daylight 11 h 14 min"),
                 "daylight line");
        checkHas(s, QStringLiteral("solar noon 12:35"), "solar noon");
        checkHas(s, QStringLiteral("3.5 mm expected in 24 h"),
                 "precip outlook total");
        checkHas(s, QStringLiteral("peak chance 80% at 15:00"),
                 "precip outlook peak");
        checkHas(s, QStringLiteral("likely from 15:00"),
                 "precip outlook first likely");
        checkHas(s, QStringLiteral("(fetched 2 h ago)"), "cache age");
        checkHas(s, QStringLiteral("US AQI 86 (Moderate)"),
                 "aqi category");
        checkHas(s, QStringLiteral("UV max 7.3 (High)"), "uv category");
        // Without the derived fields none of it is invented.
        QString bare = summaryText(pune(), false);
        checkLacks(bare, QStringLiteral("Heat index"),
                   "no invented heat index");
        checkLacks(bare, QStringLiteral("Beaufort"),
                   "no invented beaufort");
        checkLacks(bare, QStringLiteral("fetched"),
                   "no invented fetch age");
    }

    // Astro/outlook lines: twilight, moon, UV window, frost,
    // pollen — only when stamped, labelled computed/derived.
    {
        QVariantMap p = pune();
        p[QStringLiteral("civilDawn")] = QStringLiteral("06:37");
        p[QStringLiteral("civilDusk")] = QStringLiteral("18:26");
        p[QStringLiteral("goldenEvening")] =
            QStringLiteral("17:24–18:26");
        p[QStringLiteral("moonName")] = QStringLiteral("Waxing Gibbous");
        p[QStringLiteral("moonIllum")] = 78;
        p[QStringLiteral("moonrise")] = QStringLiteral("13:47");
        p[QStringLiteral("uvProtectFrom")] = QStringLiteral("10:00");
        p[QStringLiteral("uvProtectUntil")] = QStringLiteral("15:00");
        p[QStringLiteral("frostRisk")] = QStringLiteral("Frost possible");
        p[QStringLiteral("pollenType")] = QStringLiteral("Grass");
        p[QStringLiteral("pollenValue")] = 42.0;
        p[QStringLiteral("pollenCategory")] =
            QStringLiteral("Moderate");
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("civil twilight 06:37–18:26"),
                 "twilight line");
        checkHas(s, QStringLiteral("golden hour 17:24–18:26"),
                 "golden hour line");
        checkHas(s, QStringLiteral("Waxing Gibbous, 78% illuminated"),
                 "moon line");
        checkHas(s, QStringLiteral("moonrise 13:47"), "moonrise line");
        checkHas(s, QStringLiteral("sun protection 10:00–15:00"),
                 "uv protection window");
        checkHas(s, QStringLiteral("frost possible (derived"),
                 "frost derived label");
        checkHas(s, QStringLiteral("Grass pollen 42 grains/m³"),
                 "pollen line");
        QString bare = summaryText(pune(), false);
        checkLacks(bare, QStringLiteral("Moon (computed"),
                   "no invented moon");
        checkLacks(bare, QStringLiteral("pollen"),
                   "no invented pollen");
    }


    // Second depth batch lines: humidex/VPD/pollutant/window/
    // clothing/CAPE/trend — only when stamped, derived labelled.
    {
        QVariantMap p = pune();
        p[QStringLiteral("humidex")] = 41.2;
        p[QStringLiteral("humidexCategory")] =
            QStringLiteral("Great discomfort");
        p[QStringLiteral("vpdKpa")] = 1.58;
        p[QStringLiteral("diurnalRange")] = 12.7;
        p[QStringLiteral("aqiEu")] = 55;
        p[QStringLiteral("europeanAqiCategory")] =
            QStringLiteral("Moderate");
        p[QStringLiteral("dominantPollutant")] =
            QStringLiteral("PM2.5");
        p[QStringLiteral("dominantPollutantValue")] = 60.0;
        p[QStringLiteral("dominantPollutantRatio")] = 4.0;
        p[QStringLiteral("precipDominantType")] =
            QStringLiteral("Rain");
        p[QStringLiteral("snowNext24Cm")] = 3.0;
        p[QStringLiteral("nauticalDawn")] = QStringLiteral("06:10");
        p[QStringLiteral("nauticalDusk")] = QStringLiteral("18:53");
        p[QStringLiteral("sunshineFraction")] = 0.75;
        p[QStringLiteral("moonName")] = QStringLiteral("Full Moon");
        p[QStringLiteral("moonDistanceKm")] = 357000.0;
        p[QStringLiteral("nextFullMoon")] =
            QStringLiteral("2027-01-03");
        p[QStringLiteral("tempTrendWord")] =
            QStringLiteral("Warming");
        p[QStringLiteral("tempDelta6h")] = 3.0;
        p[QStringLiteral("bestWindowFrom")] =
            QStringLiteral("09:00");
        p[QStringLiteral("bestWindowUntil")] =
            QStringLiteral("10:00");
        p[QStringLiteral("bestWindowWord")] =
            QStringLiteral("Excellent");
        p[QStringLiteral("clothingAdvice")] =
            QStringLiteral("Light clothing + hat and sunscreen");
        p[QStringLiteral("capePeak")] = 2800.0;
        p[QStringLiteral("capeCategory")] =
            QStringLiteral("Strong instability");
        p[QStringLiteral("radiationPeak")] = 812.0;
        p[QStringLiteral("cloudLayerWord")] =
            QStringLiteral("High cloud dominant");
        p[QStringLiteral("pollenPeakType")] =
            QStringLiteral("Grass");
        p[QStringLiteral("pollenPeakValue")] = 88.0;
        p[QStringLiteral("pollenPeakLabel")] =
            QStringLiteral("14:00");
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("Humidex 41 (great discomfort)"),
                 "humidex line");
        checkHas(s, QStringLiteral("Vapour-pressure deficit 1.58 kPa"),
                 "vpd line");
        checkHas(s, QStringLiteral("European AQI 55 (Moderate)"),
                 "european aqi line");
        checkHas(s, QStringLiteral("Main pollutant PM2.5 60 µg/m³"),
                 "pollutant line");
        checkHas(s, QStringLiteral("4.0× WHO guideline, derived"),
                 "pollutant ratio derived label");
        checkHas(s, QStringLiteral("mostly rain"), "precip type line");
        checkHas(s, QStringLiteral("nautical twilight 06:10–18:53"),
                 "nautical line");
        checkHas(s, QStringLiteral("75% of daylight sunny"),
                 "sunshine fraction line");
        checkHas(s, QStringLiteral("357000 km away"), "moon distance");
        checkHas(s, QStringLiteral("next full moon ~2027-01-03"),
                 "next full moon line");
        checkHas(s, QStringLiteral("best outdoor window 09:00–10:00"),
                 "outdoor window line");
        checkHas(s, QStringLiteral("wear: light clothing"),
                 "clothing line");
        checkHas(s, QStringLiteral("CAPE peaks at 2800 J/kg"),
                 "cape line");
        checkHas(s, QStringLiteral("solar radiation peaks at 812"),
                 "radiation line");
        checkHas(s, QStringLiteral("Grass pollen peaks at 88"),
                 "pollen peak line");
        QString bare = summaryText(pune(), false);
        checkLacks(bare, QStringLiteral("Humidex"),
                   "no invented humidex");
        checkLacks(bare, QStringLiteral("best outdoor window"),
                   "no invented outdoor window");
        checkLacks(bare, QStringLiteral("Main pollutant"),
                   "no invented pollutant");
    }

    // Third batch lines + Markdown export.
    {
        QVariantMap p = pune();
        p[QStringLiteral("runScore")] = 82;
        p[QStringLiteral("runWord")] = QStringLiteral("Good");
        p[QStringLiteral("cycleScore")] = 64;
        p[QStringLiteral("cycleWord")] = QStringLiteral("Fair");
        p[QStringLiteral("laundryScore")] = 91;
        p[QStringLiteral("laundryWord")] =
            QStringLiteral("Excellent");
        p[QStringLiteral("starScore")] = 40;
        p[QStringLiteral("starWord")] = QStringLiteral("Poor");
        p[QStringLiteral("drivingRisk")] =
            QStringLiteral("Good driving conditions");
        p[QStringLiteral("gardenAdvice")] =
            QStringLiteral("No frost or heat stress expected");
        p[QStringLiteral("heatHealth")] =
            QStringLiteral("Extreme caution — heat cramps/exhaustion possible");
        p[QStringLiteral("coldStress")] =
            QStringLiteral("Low cold risk");
        p[QStringLiteral("uvBurnMinutes")] = 25;
        p[QStringLiteral("humidityBand")] =
            QStringLiteral("Slightly humid");
        p[QStringLiteral("pressureRate")] = 0.5;
        p[QStringLiteral("rainNow")] = true;
        p[QStringLiteral("rainStopInHours")] = 2;
        p[QStringLiteral("rainStopLabel")] =
            QStringLiteral("16:00");
        p[QStringLiteral("dryWindowHours")] = 6;
        p[QStringLiteral("dryWindowFrom")] =
            QStringLiteral("16:00");
        p[QStringLiteral("dryWindowUntil")] =
            QStringLiteral("21:00");
        p[QStringLiteral("morningWord")] =
            QStringLiteral("Heavy dew likely in the early morning");
        p[QStringLiteral("weekendLabel")] =
            QStringLiteral("Sat–Sun");
        p[QStringLiteral("weekendAvgHi")] = 33.0;
        p[QStringLiteral("weekendAvgLo")] = 23.0;
        p[QStringLiteral("weekendMaxProb")] = 20;
        p[QStringLiteral("weekendPrecipMm")] = 0.0;
        p[QStringLiteral("weekendWord")] =
            QStringLiteral("Dry weekend likely");
        p[QStringLiteral("warmRank")] = 2;
        p[QStringLiteral("warmRankTotal")] = 10;
        p[QStringLiteral("daylightChangeMinutes")] = 2;
        p[QStringLiteral("moonName")] =
            QStringLiteral("Waxing Crescent");
        p[QStringLiteral("moonTrend")] =
            QStringLiteral("Waxing · illumination +9%/day (approx)");
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("running 82/100 (good)"),
                 "running score line");
        checkHas(s, QStringLiteral("laundry drying 91/100"),
                 "laundry score line");
        checkHas(s, QStringLiteral("derived heuristic"),
                 "activity heuristic label");
        checkHas(s, QStringLiteral("good driving conditions"),
                 "driving line");
        checkHas(s, QStringLiteral("garden: no frost"),
                 "garden line");
        checkHas(s, QStringLiteral("extreme caution"),
                 "heat health line");
        checkLacks(s, QStringLiteral("low cold risk"),
                   "low cold risk omitted");
        checkHas(s, QStringLiteral("burn in ~25 min"),
                 "uv burn line");
        checkHas(s, QStringLiteral("(slightly humid)"),
                 "humidity band line");
        checkHas(s, QStringLiteral("+0.50 hPa/h"),
                 "pressure rate line");
        checkHas(s, QStringLiteral("rain easing by 16:00"),
                 "rain stop line");
        checkHas(s, QStringLiteral("longest dry window 6 h"),
                 "dry window line");
        checkHas(s, QStringLiteral("heavy dew likely"),
                 "morning dew line");
        checkHas(s, QStringLiteral("Weekend (Sat–Sun)"),
                 "weekend line");
        checkHas(s, QStringLiteral("#2 warmest of the next 10 days"),
                 "warm rank line");
        checkHas(s, QStringLiteral("daylight +2 min tomorrow"),
                 "daylight change line");
        checkHas(s, QStringLiteral("illumination +9%/day"),
                 "moon trend line");
        QString bare = summaryText(pune(), false);
        checkLacks(bare, QStringLiteral("Activity"),
                   "no invented activity scores");
        checkLacks(bare, QStringLiteral("Weekend ("),
                   "no invented weekend");
        // Markdown: heading, bullets, italic footer, no new facts.
        QString md = summaryMarkdown(
            p, false, weatherunits::WindUnit::Kmh,
            weatherunits::PressureUnit::Hpa,
            weatherunits::PrecipUnit::Mm,
            weatherunits::DistanceUnit::Km);
        check(md.startsWith(QStringLiteral("# ")),
              "markdown heading");
        checkHas(md, QStringLiteral("\n- "), "markdown bullets");
        checkHas(md, QStringLiteral("running 82/100"),
                 "markdown keeps facts");
        check(md.contains(QStringLiteral("_Updated"))
                  || md.contains(QStringLiteral("_Stale")),
              "markdown italic footer");
        check(summaryMarkdown(QVariantMap{}, false,
                              weatherunits::WindUnit::Kmh,
                              weatherunits::PressureUnit::Hpa,
                              weatherunits::PrecipUnit::Mm,
                              weatherunits::DistanceUnit::Km)
                  .isEmpty(),
              "markdown empty without forecast");
    }


    // Depth batch 4 summary + hourly export.
    {
        QVariantMap p = pune();
        p[QStringLiteral("feelsExplain")] = QStringLiteral("Humidity makes it feel warmer");
        p[QStringLiteral("feelsDelta")] = 3.0;
        p[QStringLiteral("umbrellaAdvice")] = QStringLiteral("Take an umbrella — rain likely");
        p[QStringLiteral("windDistText")] = QStringLiteral("W 75% · N 25%");
        p[QStringLiteral("precipTimeline")] = QStringLiteral("14:00 rain");
        p[QStringLiteral("stormWord")] = QStringLiteral("High thunderstorm risk (derived from CAPE 3000 J/kg)");
        p[QStringLiteral("commuteMorning")] = QStringLiteral("28°C avg, 80% precip chance — wet commute likely");
        p[QStringLiteral("petHint")] = QStringLiteral("Pets: warm (heuristic)");
        p[QStringLiteral("solarKwhPerKwp")] = 4.2;
        p[QStringLiteral("note")] = QStringLiteral("Water the plants");
        p[QStringLiteral("aqi")] = 160;
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("humidity makes it feel warmer"), "feels explain line");
        checkHas(s, QStringLiteral("take an umbrella"), "umbrella line");
        checkHas(s, QStringLiteral("wind mostly W 75%"), "wind dist line");
        checkHas(s, QStringLiteral("high thunderstorm risk"), "storm line");
        checkHas(s, QStringLiteral("morning commute"), "commute line");
        checkHas(s, QStringLiteral("solar estimate ~4.20 kWh per kWp"), "solar line");
        checkHas(s, QStringLiteral("Your note: Water the plants"), "note line");
        checkHas(s, QStringLiteral("reduce prolonged outdoor exertion"), "aqi advice line");
        QString bare = summaryText(pune(), false);
        checkLacks(bare, QStringLiteral("Your note"), "no invented note");
        checkLacks(bare, QStringLiteral("Commute (derived)"), "no invented commute");
        // Hourly CSV / Markdown table.
        QVariantMap hp = pune();
        hp[QStringLiteral("hourly")] = QVariantList{
            QVariantMap{{QStringLiteral("label"),QStringLiteral("Now")},{QStringLiteral("temp"),30.0},{QStringLiteral("feels"),32.0},{QStringLiteral("precipProb"),80},{QStringLiteral("precip"),1.5},{QStringLiteral("wind"),12.0},{QStringLiteral("gust"),30.0},{QStringLiteral("uv"),5.0},{QStringLiteral("humidity"),70},{QStringLiteral("condition"),QStringLiteral("Rain, heavy")}},
            QVariantMap{{QStringLiteral("label"),QStringLiteral("15:00")},{QStringLiteral("temp"),29.0}}};
        QString csv = hourlyCsv(hp, false);
        check(csv.startsWith(QStringLiteral("hour,temp_c,feels_c")), "csv header");
        checkHas(csv, QStringLiteral("\"Rain, heavy\""), "csv escapes comma");
        checkHas(csv, QStringLiteral("15:00,29.0,,,,,,,,"), "csv missing cells empty");
        check(hourlyCsv(hp, true).contains(QStringLiteral("temp_f")), "csv fahrenheit header");
        check(hourlyCsv(QVariantMap{}, false).isEmpty(), "csv empty no forecast");
        QString table = hourlyMarkdownTable(hp, false);
        check(table.startsWith(QStringLiteral("| hour | temp_c")), "md table header");
        checkHas(table, QStringLiteral("| Now | 30.0 |"), "md table row");
        check(hourlyMarkdownTable(QVariantMap{}, false).isEmpty(), "md table empty");
    }

    // Backend batch1028: a finite-but-impossible restored snapshot
    // value must never reach qRound (1e30 wrapped to -2147483648)
    // or print as a fake measurement in the copied summary/CSV.
    // The units formatters reject these (batch448); summary's own
    // temp/percent/count formatting must too.
    {
        QVariantMap p = pune();
        p[QStringLiteral("temp")] = 1e30;
        check(summaryText(p, false).isEmpty(),
              "impossible temp yields empty summary");
        p = pune();
        p[QStringLiteral("temp")] = -500.0;
        check(summaryText(p, false).isEmpty(),
              "below-absolute-zero temp yields empty summary");
        p = pune();
        p[QStringLiteral("feels")] = 1e30;
        p[QStringLiteral("hi")] = 1e30;
        p[QStringLiteral("humidity")] = 1e30;
        p[QStringLiteral("aqi")] = -5;
        p[QStringLiteral("uvMax")] = -2.0;
        p[QStringLiteral("beaufort")] = 99;
        p[QStringLiteral("beaufortLabel")] = QStringLiteral("Hurricane");
        QString s = summaryText(p, false);
        checkHas(s, QStringLiteral("Partly cloudy, 31°C"),
                 "real temp survives impossible optional fields");
        checkLacks(s, QStringLiteral("-2147483648"),
                   "no qRound wrap in summary");
        checkLacks(s, QStringLiteral("feels like"),
                   "impossible feels-like omitted");
        checkLacks(s, QStringLiteral("Humidity"),
                   "impossible humidity omitted");
        checkLacks(s, QStringLiteral("US AQI"),
                   "negative AQI omitted");
        checkLacks(s, QStringLiteral("UV max"),
                   "negative UV omitted");
        checkLacks(s, QStringLiteral("Beaufort 99"),
                   "impossible Beaufort omitted");
        // Hourly rows: impossible temp/probability never printed.
        p = pune();
        p[QStringLiteral("hourly")] = QVariantList{
            QVariantMap{{QStringLiteral("label"), QStringLiteral("Now")},
                        {QStringLiteral("temp"), 1e30},
                        {QStringLiteral("precipProb"), 1e30}},
            QVariantMap{{QStringLiteral("label"), QStringLiteral("11 AM")},
                        {QStringLiteral("temp"), 30.0},
                        {QStringLiteral("precipProb"), 250}}};
        s = summaryText(p, false);
        checkLacks(s, QStringLiteral("-2147483648"),
                   "no qRound wrap in hourly summary");
        checkLacks(s, QStringLiteral("250% precip"),
                   "impossible precip probability omitted");
        checkHas(s, QStringLiteral("11 AM 30°C"),
                 "real hourly temp survives");
        QString csv = hourlyCsv(p, false);
        checkLacks(csv, QStringLiteral("1000000000000000000000000000000"),
                   "impossible hourly temp not in CSV");
        checkLacks(csv, QStringLiteral(",250,"),
                   "impossible hourly probability not in CSV");
        // Genuine extremes still summarise.
        p = pune();
        p[QStringLiteral("temp")] = -60.0;
        p[QStringLiteral("humidity")] = 100;
        s = summaryText(p, false);
        checkHas(s, QStringLiteral("-60°C"), "real extreme temp shown");
        checkHas(s, QStringLiteral("Humidity 100%"),
                 "real extreme humidity shown");
    }
    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAILED" : "OK", checks, failures);
    return failures ? 1 : 0;
}
