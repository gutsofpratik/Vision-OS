#pragma once
#include "derived.h"
#include "location.h"
#include "units.h"
#include <QDateTime>
#include <QDBusObjectPath>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QVariantList>

// Live weather from Open-Meteo (free, no API key). Places are found via
// the geocoding API (search-as-you-type suggestions, pick one to add),
// then current + hourly (24 h) + daily (7 d) forecasts are fetched over
// HTTPS. Saved places and the last successful forecast snapshot persist
// as JSON in the app data folder, so an offline start shows the last
// real data clearly marked stale — never invented weather. With no
// successful fetch ever, a place shows no weather and says why.
//
// Current location: a system fix (GeoClue2, system D-Bus) first;
// when the system cannot produce one (no agent/source — the common
// VM case — refusal, or timeout) an approximate location from the
// internet connection is used and labelled approximate, never
// passed off as precise. The last known current-location place is
// shown instantly while a fresh fix is fetched. Notes are plain
// language (src/location.*); raw service errors never reach the UI.
//
// Severe-weather alerts are per place: thresholds derived from the
// Open-Meteo forecast (labelled derived, not official) plus, for US
// coordinates, official National Weather Service alerts from
// api.weather.gov (labelled official). New severe alerts are sent
// once via org.freedesktop.Notifications (ids persisted, so the
// 30-minute refresh never re-notifies the same alert).
//
// Wind and pressure units (src/units.*) are chosen independently of
// the °C/°F toggle and persisted in places.json; a store written
// before they existed starts from the old behaviour (mph iff °F,
// hPa) and is then the user's own choice. Stored measurements stay
// metric; only display formatting converts.
//
// The Air Quality Map is a real OpenStreetMap tile map centred on the
// selected place (layout math in src/maptiles.*). Only the tiles on
// screen are fetched, with an identifying User-Agent, and they are
// cached on disk (30-day expiry, size-capped) per the OSM tile usage
// policy; the UI shows the required attribution. A tile that cannot
// be fetched leaves an honest gap + note — never a fake map.
class WeatherBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Weather)
    QML_SINGLETON
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool searching READ searching NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString searchNote READ searchNote NOTIFY changed)
    Q_PROPERTY(bool fahrenheit READ fahrenheit WRITE setFahrenheit NOTIFY changed)
    // Canonical unit strings (weatherunits::*ToString); setters
    // ignore an unparseable value rather than guessing a unit.
    Q_PROPERTY(QString windUnit READ windUnit WRITE setWindUnit NOTIFY changed)
    Q_PROPERTY(QString pressureUnit READ pressureUnit WRITE setPressureUnit NOTIFY changed)
    Q_PROPERTY(QString precipUnit READ precipUnit WRITE setPrecipUnit NOTIFY changed)
    Q_PROPERTY(QString distanceUnit READ distanceUnit WRITE setDistanceUnit NOTIFY changed)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY changed)
    Q_PROPERTY(bool locating READ locating NOTIFY changed)
    Q_PROPERTY(QString locationNote READ locationNote NOTIFY changed)
    // Air Quality Map: laid-out tiles for the current view (maps:
    // source file URL (empty until cached), left, top, ready), an
    // honest failure note, and the persisted zoom level.
    Q_PROPERTY(QVariantList mapTiles READ mapTiles NOTIFY changed)
    Q_PROPERTY(QString mapNote READ mapNote NOTIFY changed)
    Q_PROPERTY(bool mapLoading READ mapLoading NOTIFY changed)
    Q_PROPERTY(int mapZoom READ mapZoom WRITE setMapZoom NOTIFY changed)
public:
    explicit WeatherBackend(QObject* parent = nullptr);
    QVariantList places() const { return m_places; }
    QVariantList searchResults() const { return m_searchResults; }
    bool busy() const {
        return m_pending > 0 || m_fetchActive || !m_fetchQueue.isEmpty();
    }
    bool searching() const { return m_searching; }
    QString error() const { return m_error; }
    QString searchNote() const { return m_searchNote; }
    bool fahrenheit() const { return m_fahrenheit; }
    void setFahrenheit(bool v);
    QString windUnit() const {
        return weatherunits::windUnitToString(m_windUnit);
    }
    void setWindUnit(const QString& v);
    QString pressureUnit() const {
        return weatherunits::pressureUnitToString(m_pressureUnit);
    }
    void setPressureUnit(const QString& v);
    QString precipUnit() const {
        return weatherunits::precipUnitToString(m_precipUnit);
    }
    void setPrecipUnit(const QString& v);
    QString distanceUnit() const {
        return weatherunits::distanceUnitToString(m_distanceUnit);
    }
    void setDistanceUnit(const QString& v);
    // Display formatting in the chosen units, from the stored
    // metric values (km/h, hPa, mm, km, m); "—" for a missing
    // measurement. QML must read the matching unit property in the
    // same binding so a unit change re-evaluates it.
    Q_INVOKABLE QString formatWind(double kmh) const {
        return weatherunits::formatWind(kmh, m_windUnit);
    }
    Q_INVOKABLE QString formatPressure(double hpa) const {
        return weatherunits::formatPressure(hpa, m_pressureUnit);
    }
    Q_INVOKABLE QString formatPrecip(double mm) const {
        return weatherunits::formatPrecip(mm, m_precipUnit);
    }
    Q_INVOKABLE QString formatVisibility(double km) const {
        return weatherunits::formatVisibility(km, m_distanceUnit);
    }
    Q_INVOKABLE QString formatElevation(double metres) const {
        return weatherunits::formatElevation(metres, m_distanceUnit);
    }
    Q_INVOKABLE QString formatSnow(double cm) const {
        return weatherunits::formatSnow(cm, m_precipUnit);
    }
    int selectedIndex() const { return m_selected; }
    void setSelectedIndex(int v);
    bool locating() const { return m_locating; }
    QString locationNote() const { return m_locationNote; }
    QVariantList mapTiles() const { return m_mapTiles; }
    QString mapNote() const { return m_mapNote; }
    bool mapLoading() const {
        return !m_mapInFlight.isEmpty() || !m_mapQueue.isEmpty();
    }
    int mapZoom() const { return m_mapZoom; }
    void setMapZoom(int v);
    // Search-as-you-type: fills searchResults (name/region/lat/lon/…).
    Q_INVOKABLE void searchPlaces(const QString& query);
    Q_INVOKABLE void clearSearch();
    // Add the suggestion at `index` in searchResults; returns its place
    // index (existing index if already saved, -1 if invalid).
    Q_INVOKABLE int addSearchResult(int index);
    // Legacy one-shot: geocode `name`, add the first match.
    Q_INVOKABLE void addPlace(const QString& name);
    Q_INVOKABLE void removePlace(int index);
    // Reorder saved places (sidebar order, persisted in places.json).
    // The selection keeps pointing at the same place. In-flight
    // fetches are keyed by coordinates, so moving a place mid-refresh
    // is safe. Returns false for an out-of-range or no-op move.
    Q_INVOKABLE bool movePlace(int from, int to);
    Q_INVOKABLE bool movePlaceBy(int index, int delta);
    // Nickname a saved place ("Home"); empty clears it. The
    // geocoded name/region stay stored and shown as the subtitle,
    // and fetches (keyed by coordinates) are unaffected.
    Q_INVOKABLE bool renamePlace(int index, const QString& nickname);
    // User note for a place ("pack layers for the coast"); empty
    // clears. Persisted in places.json (trimmed, 200-char cap),
    // shown in the UI and labelled "Your note" in copied summaries.
    Q_INVOKABLE bool setPlaceNote(int index, const QString& note);
    // Pin/unpin a saved place: pinned places float to the top of
    // the sidebar (stable order, selection follows its place;
    // src/placeorder.*). Persisted in places.json.
    Q_INVOKABLE bool togglePin(int index);
    // Derived-metric helpers for QML (src/derived.*): snapshot age
    // from the real fetch time, signed temperature differences in
    // the chosen unit, daylight progress for the sun arc (-1 when
    // sunrise/sunset are unusable), hourly precip bar fraction and
    // the alert severity roll-up. Pure; no weather is invented.
    Q_INVOKABLE QString cacheAgeLabel(qint64 fetchedAtEpoch) const {
        return weatherderived::cacheAgeLabel(
            fetchedAtEpoch, QDateTime::currentSecsSinceEpoch());
    }
    Q_INVOKABLE QString tempDelta(double deltaC) const {
        return weatherderived::formatTempDelta(deltaC, m_fahrenheit);
    }
    Q_INVOKABLE double sunProgress(int nowMinutes,
                                   const QString& sunrise,
                                   const QString& sunset) const {
        auto f = weatherderived::sunProgress(nowMinutes, sunrise,
                                             sunset);
        return f ? *f : -1.0;
    }
    Q_INVOKABLE double precipProbFraction(double probPct) const {
        return weatherderived::precipProbFraction(probPct);
    }
    Q_INVOKABLE QString alertSummaryText(
        const QVariantList& alerts) const {
        return weatherderived::alertSummaryText(alerts);
    }
    // Saved places side by side against the selected place
    // (src/derived.* placeComparison); rows carry only fields
    // each place actually has.
    Q_INVOKABLE QVariantList comparisonRows() const {
        return weatherderived::placeComparison(m_places, m_selected);
    }
    // Plain-text summary of a place (src/summary.*) in the current
    // units; empty when the place has no forecast yet. copySummary
    // puts it on the system clipboard, returning false (and leaving
    // the clipboard untouched) when there is nothing to copy.
    Q_INVOKABLE QString summaryText(int index) const;
    Q_INVOKABLE bool copySummary(int index);
    // Same summary as Markdown (heading + bullets) for notes /
    // chat apps; empty / false when there is no forecast to copy.
    Q_INVOKABLE QString summaryMarkdown(int index) const;
    Q_INVOKABLE bool copySummaryMarkdown(int index);
    // Hourly forecast table export (src/summary.*): CSV / Markdown
    // table of the next-24 h list; empty/false with no forecast.
    Q_INVOKABLE QString hourlyCsv(int index) const;
    Q_INVOKABLE bool copyHourlyCsv(int index);
    Q_INVOKABLE QString hourlyMarkdownTable(int index) const;
    Q_INVOKABLE bool copyHourlyMarkdownTable(int index);
    // "Sunset in 2 h 14 min" from place-local minutes (derived.*);
    // empty when sunrise/sunset are unusable (e.g. polar day).
    Q_INVOKABLE QString sunCountdown(int nowMinutes,
                                     const QString& sunrise,
                                     const QString& sunset) const {
        return weatherderived::sunCountdownWord(nowMinutes, sunrise,
                                                sunset);
    }
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE void refreshPlace(int index);
    // Find the current location and select (creating or updating)
    // the "current location" place: cached place shown instantly,
    // system fix first, honest approximate fallback after that.
    // Total failure sets a plain-language locationNote and keeps
    // any last-known place on screen.
    Q_INVOKABLE void useCurrentLocation();
    // Centre the Air Quality Map on a place at the current zoom for
    // a width x height viewport; fetches (or reuses cached) tiles.
    // Repeat calls with the same view are no-ops, so QML may call it
    // on every resize/place change. retryMap re-asks for tiles that
    // failed (e.g. after coming back online).
    Q_INVOKABLE void setMapView(double lat, double lon,
                                int width, int height);
    Q_INVOKABLE void retryMap();
signals:
    void changed();
private slots:
    void onLocationUpdated(const QDBusObjectPath& oldPath,
                           const QDBusObjectPath& newPath);
private:
    bool copyText(const QString& text);
    QString storePath() const;
    void load();
    void save() const;
    int addResolved(const QString& name, const QString& region,
                    double lat, double lon);
    // Open-Meteo's free tier 429s above 5 concurrent requests and
    // counts weighted calls against a per-network quota, so forecast
    // fetches are queued and sent strictly one place at a time
    // (forecast, then its air-quality call), never in parallel.
    void fetchForecast(int index); // enqueue (deduped by coordinates)
    void fetchForecastNow(int index);
    void processFetchQueue();
    void finishFetch();
    // GeoClue2 client lifecycle (system bus). One client object is
    // kept and Stop()ed between sessions (DeleteClient + immediate
    // GetClient races: GetClient can hand back the client being
    // deleted). Every session carries a generation; watchers from
    // a timed-out session must not apply into, or kill, the next.
    // System fix failed: fall through to the approximate lookup
    // (same generation, still locating) instead of erroring out.
    void geoClueFailed(weatherlocation::Failure failure,
                       int generation);
    void startIpFallback(weatherlocation::Failure failure,
                         int generation, bool secondService);
    void locationFailed(weatherlocation::Failure failure,
                        int generation);
    int currentLocationIndex() const;
    void stopLocationClient();
    void beginLocationSession(int generation, bool freshClientRetry);
    void startLocationClient(int generation, bool freshClientRetry);
    // fromCache: the Client.Location property may hold an old fix;
    // it is only accepted when its Timestamp is fresh, otherwise we
    // keep waiting for LocationUpdated.
    void readLocation(const QString& locationPath, int generation,
                      bool fromCache);
    void applyLocationFix(const weatherlocation::Fix& fix,
                          const QString& description,
                          const QDateTime& fixTime, bool fixStale);
    void reverseGeocodeCurrent(double lat, double lon);
    // Alert chain tail: NWS official alerts (US only), then notify.
    int findPlace(double lat, double lon) const;
    void fetchNwsAlerts(double lat, double lon);
    void notifyNewAlerts(int index);
    void sendNotification(const QVariantMap& alert, const QString& placeName);
    void beginRequest();
    void endRequest();
    // Map tile cache/fetch plumbing (see the class comment). Keys
    // are the cache-relative paths from weathermap::tileCachePath.
    QString mapCacheDir() const;
    void refreshMapTiles(); // relayout current view + queue fetches
    void processMapQueue();
    void pruneMapCache() const;
    QVariantList m_places;        // maps, see backend.cpp for keys
    QVariantList m_searchResults; // maps: name, region, lat, lon, tz
    QString m_error;
    QString m_searchNote;
    bool m_fahrenheit = false;
    weatherunits::WindUnit m_windUnit = weatherunits::WindUnit::Kmh;
    weatherunits::PressureUnit m_pressureUnit =
        weatherunits::PressureUnit::Hpa;
    weatherunits::PrecipUnit m_precipUnit = weatherunits::PrecipUnit::Mm;
    weatherunits::DistanceUnit m_distanceUnit =
        weatherunits::DistanceUnit::Km;
    bool m_searching = false;
    int m_selected = 0;
    int m_pending = 0;
    int m_searchSeq = 0; // drops out-of-order search replies
    QString m_searchQuery; // in-flight query, for dedupe
    QVector<QPair<double, double>> m_fetchQueue; // place coordinates
    bool m_fetchActive = false;
    bool m_locating = false;
    bool m_locationReading = false; // a fix is being read; ignore repeats
    QString m_locationNote;
    QString m_clientPath; // GeoClue2 client object path (kept, stopped)
    bool m_clientConfigured = false; // DesktopId/accuracy already set
    int m_locationGeneration = 0;
    QTimer m_locationTimer;
    // Alert ids already notified (id -> epoch seconds), persisted so
    // refreshes and restarts do not repeat a notification.
    QHash<QString, qint64> m_notifiedAlerts;
    // Alert ids with a notification in flight. Kept apart from
    // m_notifiedAlerts so no save() during delivery can persist a
    // tentative mark: only a delivered notification is recorded,
    // a failed one stays retryable across restarts too.
    QSet<QString> m_pendingAlerts;
    // Air Quality Map view + tile fetch state.
    QVariantList m_mapTiles;
    QString m_mapNote;
    int m_mapZoom = 10; // weathermap::kDefaultZoom, set in load()
    bool m_mapViewSet = false;
    double m_mapLat = 0, m_mapLon = 0;
    int m_mapWidth = 0, m_mapHeight = 0;
    QSet<QString> m_mapInFlight; // cache keys being fetched
    QSet<QString> m_mapFailed;   // keys that failed (until retry)
    QStringList m_mapQueue;      // keys waiting for a fetch slot
    QNetworkAccessManager m_net;
};
