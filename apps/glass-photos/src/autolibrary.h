#pragma once
#include <QByteArray>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

// Auto-library + Map pure logic (no QObject/network/filesystem writes):
// which files count as photos, how duplicate copies collapse to one
// library entry, deleted-photo tombstones, user-added locations,
// Web-Mercator tile math for the Map view, pin clustering and
// place-search result parsing. The backend owns watching, scanning,
// fetching and persistence; this module only decides.
namespace GlassAutoLibrary {

// Image extensions Photos lists (lowercase, no dot). HEIC/HEIF are
// listed when the system image plugins can read them; listing the
// extension here only makes the scan consider the file -- the grid
// thumbnail honestly fails for an unreadable file, never faked.
QStringList imageExtensions();
bool isImagePath(const QString& path);
// Browser/download partials (.crdownload, .part, .download, .tmp)
// are never library photos; the finished rename triggers the watcher.
bool isPartialPath(const QString& path);

// One scanned candidate. priority: lower wins when the same photo
// exists in several roots (Pictures 0, Desktop 1, Downloads 2).
struct Candidate {
    QString path;       // as scanned
    QString canonical;  // canonical path (symlinks resolved)
    qint64 size = 0;
    QString hash;       // sha256 hex, may be empty when unknown
    int priority = 9;
};
// Collapse candidates to one entry per photo: same canonical path
// first, then same content hash (only when both hashes are known
// and sizes match). Winner = lowest priority, then shortest path,
// then lexicographic -- deterministic. Returned paths sorted.
QStringList dedupeCandidates(const QVector<Candidate>& candidates);

// Deleted-from-library tombstones: deleting a photo in Photos must
// not resurrect it (or an identical copy elsewhere) on the next
// watcher scan. JSON: [{path, hash}]. Parse is tolerant: junk
// entries are dropped, never invented.
struct Tombstone { QString path; QString hash; };
// Security batch451: both stores are loaded in the PhotosBackend
// constructor from files another process can plant/replace, so
// counts and field lengths are capped at parse time (a planted
// store must not freeze the library scan's per-candidate
// tombstone check or bloat memory/QML). Caps are generous vs
// real use (one entry per deleted/located photo).
inline constexpr int kMaxTombstones = 10000;
inline constexpr int kMaxUserLocations = 10000;
inline constexpr int kMaxStorePathChars = 4096;
inline constexpr int kMaxLocationLabelChars = 256;
// Single-line display label with control/format (bidi override,
// zero-width) characters stripped and length capped.
QString cleanLocationLabel(const QString& label);
QVector<Tombstone> parseTombstones(const QByteArray& json, bool* ok = nullptr);
QByteArray serializeTombstones(const QVector<Tombstone>& stones);
bool isTombstoned(const QVector<Tombstone>& stones,
                  const QString& path, const QString& hash);

// User-added photo locations: JSON object path -> {lat, lon, label}.
// Only usable coordinates survive a parse (see places::usable).
struct UserLocation { double latitude = 0; double longitude = 0; QString label; };
QHash<QString, UserLocation> parseUserLocations(const QByteArray& json,
                                                bool* ok = nullptr);
QByteArray serializeUserLocations(
    const QHash<QString, UserLocation>& locations);

// ---- Map tiles (Web Mercator slippy map, OpenStreetMap) --------
// Same policy as Weather's map: only on-screen tiles, identifying
// User-Agent, visible attribution, disk cache. Pure layout here.
inline constexpr int kTileSize = 256;
inline constexpr int kMinZoom = 2;
inline constexpr int kMaxZoom = 18;
int clampZoom(int zoom);
double normalizeLongitude(double lon);
double clampLatitude(double lat);
QPointF worldPixel(double lat, double lon, int zoom);
// Inverse of worldPixel (drop-a-pin: viewport pixel -> coordinate).
void latLonForWorldPixel(double x, double y, int zoom,
                         double& lat, double& lon);
struct Tile { int z = 0, x = 0, y = 0; double left = 0, top = 0; };
QVector<Tile> tilesFor(double lat, double lon, int zoom,
                       int width, int height);
QString tileUrl(int z, int x, int y);
QString tileCachePath(int z, int x, int y);
bool isPng(const QByteArray& body);
// Project a coordinate into a viewport centred on (clat, clon).
QPointF project(double lat, double lon, double clat, double clon,
                int zoom, int width, int height);

// Pin clustering in viewport pixels: places closer than
// `radiusPx` merge into one cluster pin (count summed, paths
// unioned, centroid averaged by count). Input place maps carry
// latitude/longitude/count/paths/label/key/cover; output maps add
// x/y (viewport pixels) and clustered (bool). Deterministic order:
// largest cluster first.
QVariantList clusterPins(const QVariantList& places, double clat,
                         double clon, int zoom, int width, int height,
                         double radiusPx = 56.0);

// Nominatim search JSON -> [{label, latitude, longitude}].
// Entries without usable coordinates are dropped.
QVariantList parsePlaceSearch(const QByteArray& json);

} // namespace GlassAutoLibrary
