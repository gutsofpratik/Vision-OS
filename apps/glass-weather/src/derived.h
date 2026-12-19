#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

// Derived weather metrics, kept pure (no QObject/network/filesystem)
// so the harness in tests/ can exercise them directly, like
// units/summary/placeorder/maptiles. Every function works from real
// measurements the backend already fetched (Open-Meteo current /
// hourly / daily values, metric) — nothing here invents weather, and
// a metric whose formula is not valid for the inputs returns
// nullopt / an empty string so the UI omits it instead of showing a
// number the formula cannot support.
namespace weatherderived {

// --- Comfort metrics -------------------------------------------------
// NWS Rothfusz heat index (with the low/high-humidity adjustments).
// Only defined in its published domain: air temperature at least
// 80 °F (26.7 °C); below that the apparent temperature already says
// it, so this returns nullopt rather than a dressed-up air temp.
std::optional<double> heatIndexC(double tempC, double humidityPct);
// Environment Canada / NWS wind chill. Only defined for
// tempC <= 10 °C and wind above 4.8 km/h (below that, exposed skin
// loses no meaningful extra heat).
std::optional<double> windChillC(double tempC, double windKmh);
// Magnus-formula dew point (a=17.27, b=237.7 °C). Cross-checks the
// API's dew_point_2m; humidity must be in (0, 100].
std::optional<double> dewPointC(double tempC, double humidityPct);
// Stull (2011) wet-bulb approximation; published validity roughly
// -20..50 °C and 5..99 % RH, enforced here.
std::optional<double> wetBulbC(double tempC, double humidityPct);
// Absolute humidity (g/m³) from temperature + relative humidity.
std::optional<double> absoluteHumidityGm3(double tempC,
                                          double humidityPct);
// Which comfort effect governs right now, for the Feels Like card:
// "heat index" / "wind chill" when those formulas apply and move
// the feel by at least 1 °C, else "" (plain apparent temperature).
QString feelsLikeDriver(double tempC, double humidityPct,
                        double windKmh);
// Dew-point comfort band (how muggy the air feels), "" if invalid.
QString dewPointComfort(double dewPointC);
// WHO UV band + protection guidance; "" for a missing/negative UV.
QString uvCategory(double uv);
QString uvAdvice(double uv);
// US EPA AQI band; "" for a missing/negative AQI.
QString aqiCategory(double aqi);

// --- Wind ------------------------------------------------------------
// Beaufort force number (0..12) and its label ("Fresh breeze").
// -1 / "" for a missing or negative speed.
int beaufort(double windKmh);
QString beaufortLabel(double windKmh);
// 16-point compass ("NNE"); degrees wrap, NaN gives "".
QString compass16(double degrees);

// --- Sky / visibility ------------------------------------------------
// Visibility band in km ("Dense fog" .. "Exceptionally clear");
// "" for the backend's -1 "not reported" sentinel / invalid input.
QString visibilityCategory(double km);
// Cloud-cover word for 0..100 %; "" outside that range.
QString cloudCoverWord(double pct);

// --- Sun -------------------------------------------------------------
// Minutes since midnight for a strict "HH:mm" place-local time;
// nullopt for anything else (never guessed).
std::optional<int> parseClockMinutes(const QString& hhmm);
// Daylight length and solar-noon midpoint from sunrise/sunset.
// nullopt when either time is invalid or sunset <= sunrise (polar
// day/night is not represented by these two strings, so we say
// nothing rather than fabricate a length).
std::optional<int> daylightMinutes(const QString& sunrise,
                                   const QString& sunset);
QString solarNoon(const QString& sunrise, const QString& sunset);
// 0..1 progress of `nowMinutes` through the daylight span, clamped;
// nullopt for an invalid span. Drives the sunrise/sunset arc.
std::optional<double> sunProgress(int nowMinutes,
                                  const QString& sunrise,
                                  const QString& sunset);
// "11 h 14 min" / "45 min" / "2 h"; "" for negative input.
QString formatDurationMinutes(int minutes);
// Signed temperature *difference* in the chosen unit: a 5 °C delta
// is a 9 °F delta (no +32 offset — the old Averages card showed the
// raw °C number with a °F label). "+3°C" / "-2°F" / "0°C".
QString formatTempDelta(double deltaC, bool fahrenheit);

// --- Pressure --------------------------------------------------------
// 3-hour pressure tendency word from the change in hPa:
// rapid fall/rise at >= 2 hPa, falling/rising at >= 0.5, else
// steady. "" for non-finite input.
QString pressureTrendWord(double deltaHpa3h);
// Change between series[index] and series[index-hoursBack]; nullopt
// when either end is missing/non-finite. Series is hourly hPa.
std::optional<double> seriesDelta(const QVariantList& series,
                                  int index, int hoursBack);

// --- Precipitation outlook (next-24 h hourly list) -------------------
// Reads the backend's hourly maps (label / precipProb / precip mm).
// Fields the API omitted stay absent in the result (peakProb -1,
// empty labels, totalMm nullopt) — never zero-filled.
struct PrecipOutlook {
    int peakProb = -1;          // highest hourly probability, %
    QString peakLabel;          // hour label of that peak
    QString firstLikelyLabel;   // first hour at >= 50 %
    std::optional<double> totalMm; // summed hourly amount
    int wetHours = 0;           // hours with amount > 0
};
PrecipOutlook precipOutlook(const QVariantList& hourly);
// Bar fraction 0..1 for the hourly probability chart; invalid or
// missing probability is 0 (an empty bar, with "—" as its label).
double precipProbFraction(double probPct);

// --- Alerts ----------------------------------------------------------
// Severity roll-up for the banner/sidebar: counts, the highest
// severity present, and how many are official. Unknown severities
// count as advisory, matching the backend's sort rank.
struct AlertSummary {
    int total = 0;
    int official = 0;
    int extreme = 0, severe = 0, warning = 0, watch = 0, advisory = 0;
    QString highest; // "" when there are no alerts
};
AlertSummary alertSummary(const QVariantList& alerts);
// "3 alerts · highest Severe · 1 official" ("" when none).
QString alertSummaryText(const QVariantList& alerts);

// --- Week insights (daily list) --------------------------------------
// Warmest/coldest/wettest day labels, mean high/low and total
// precipitation across the days that actually carry those fields;
// absent fields stay absent (empty label / nullopt).
struct WeekInsights {
    QString warmestDay, coldestDay, wettestDay;
    std::optional<double> avgHiC, avgLoC, totalPrecipMm;
};
WeekInsights weekInsights(const QVariantList& daily);


// --- Hourly outlooks (next-24 h hourly list) -------------------------
// Same honesty rule as precipOutlook: a field the API omitted (or
// the backend's -1 sentinel) is skipped, never zero-filled, and an
// outlook with no usable hours stays empty/absent.
struct UvOutlook {
    std::optional<double> peak; // highest hourly UV index
    QString peakLabel;
    QString protectFrom, protectUntil; // first/last hour UV >= 3
    int hoursAtLeast3 = 0, hoursAtLeast6 = 0;
};
UvOutlook uvOutlook(const QVariantList& hourly); // reads "uv"

struct TempOutlook {
    std::optional<double> minTempC, maxTempC;
    QString minLabel, maxLabel;
    std::optional<double> minFeelsC, maxFeelsC;
};
TempOutlook tempOutlook(const QVariantList& hourly);

struct WindOutlook {
    std::optional<double> peakGustKmh, peakWindKmh;
    QString peakGustLabel, peakGustCompass; // from "windDir" that hour
};
WindOutlook windOutlook(const QVariantList& hourly);

// Fog risk from the forecast itself: lowest visibility, tightest
// temperature/dew-point spread and the humidity at that hour.
// word is "High fog risk" / "Moderate fog risk" / "Low fog risk",
// "" when neither visibility nor dew point was reported.
struct FogOutlook {
    std::optional<double> minVisibilityKm;
    QString minVisibilityLabel;
    std::optional<double> minSpreadC; // temp - dew point
    QString word;
};
FogOutlook fogOutlook(const QVariantList& hourly);

// Frost from the coldest forecast hour: "Frost likely" at/below
// 0 °C, "Frost possible" at/below 2 °C, else "". Derived from the
// forecast, not an official warning (the UI/alerts label it so).
struct FrostOutlook {
    std::optional<double> minTempC;
    QString minLabel, word;
};
FrostOutlook frostOutlook(const QVariantList& hourly);

// First hour precipitation becomes likely (chance >= 50 % or
// amount >= 0.1 mm); inHours is its index in the next-24 h list
// (0 = the current hour), -1 when no hour qualifies.
struct RainStart {
    int inHours = -1;
    QString label;
};
RainStart rainStart(const QVariantList& hourly);

// --- Pollen (Open-Meteo CAMS, Europe only) ---------------------------
// Grains/m³ band; "" for missing/negative. The dominant type is
// the highest reported of the known CAMS pollen types; when every
// type is absent/null (outside CAMS coverage) the reading is
// empty so the UI says "not reported", never "none".
QString pollenCategory(double grainsPerM3);
struct PollenReading {
    QString type; // "Grass", "Birch", ...
    std::optional<double> value;
    QString category;
};
PollenReading dominantPollen(const QVariantMap& byType);

// --- Saved-place comparison ------------------------------------------
// One row per saved place (sidebar order) against the selected
// place: name, hasData, and when both have data tempC, deltaC
// (this place minus selected), condition, hiC/loC, windKmh, aqi —
// each present only when the place actually carries it.
QVariantList placeComparison(const QVariantList& places,
                             int selectedIndex);

// --- Cache staleness -------------------------------------------------
// Age of a persisted snapshot from its real fetch time (epoch
// seconds, stamped by the backend on a successful fetch — distinct
// from the place-local forecast "updated" string). A fetch time in
// the future (clock skew) reads as just-fetched, never negative.
enum class Staleness { Fresh, Aging, Stale, VeryStale };
Staleness stalenessTier(qint64 fetchedAtEpoch, qint64 nowEpoch);
// "just now" / "5 min ago" / "2 h ago" / "3 d ago"; "" when the
// fetch time is unknown (<= 0, e.g. a snapshot from before this
// was stamped).
QString cacheAgeLabel(qint64 fetchedAtEpoch, qint64 nowEpoch);

} // namespace weatherderived
