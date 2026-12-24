#pragma once
#include <QByteArray>
#include <QPointF>
#include <QString>
#include <QVector>

// Slippy-map (Web Mercator) tile math for the Air Quality Map panel,
// kept pure (no QObject/network/filesystem) so the harness in tests/
// can exercise it directly, like placeorder/summary. The backend owns
// fetching and caching the tiles this module lays out.
//
// Tiles come from OpenStreetMap's standard tile layer. Its usage
// policy is honoured by the backend (identifying User-Agent, visible
// attribution in the UI, on-disk cache, only the tiles actually on
// screen are requested — never bulk or pre-fetching). This module
// only computes which tiles a viewport needs and where each one goes.
namespace weathermap {

inline constexpr int kTileSize = 256;
inline constexpr int kMinZoom = 3;
inline constexpr int kMaxZoom = 16;
inline constexpr int kDefaultZoom = 10;
// Web Mercator cannot represent the poles; latitude is clamped to
// the square-world limit instead of producing tiles past the edge.
inline constexpr double kMaxLatitude = 85.05112878;

// One tile of a laid-out viewport: tile (x, y) at zoom z, drawn with
// its top-left corner at (left, top) viewport pixels (either may be
// negative — the viewport centre is the place, tiles are clipped).
struct Tile {
    int z = 0;
    int x = 0;
    int y = 0;
    double left = 0;
    double top = 0;
};

int clampZoom(int zoom);
// Longitude wrapped into [-180, 180): 181 -> -179, 180 -> -180, so a
// place on the antimeridian centres on the seam and the viewport
// wraps to tiles on both sides instead of running off the world.
double normalizeLongitude(double lon);
double clampLatitude(double lat);

// Centre of the place in world pixels at `zoom` (world is
// 256 * 2^zoom square). Latitude is clamped, longitude normalised.
QPointF worldPixel(double lat, double lon, int zoom);

// Tiles covering a width x height viewport centred on the place, in
// row-major order. x wraps around the antimeridian; rows past the
// poles are omitted (blank, never a repeated/stretched tile). Empty
// for a non-finite or out-of-range latitude, a non-finite longitude,
// or a non-positive / absurd viewport.
QVector<Tile> tilesFor(double lat, double lon, int zoom,
                       int width, int height);

// https://tile.openstreetmap.org/{z}/{x}/{y}.png, or empty when the
// tile address is outside the zoom's grid.
QString tileUrl(int z, int x, int y);
// Cache-relative path "{z}/{x}/{y}.png", or empty when invalid.
QString tileCachePath(int z, int x, int y);

// A downloaded body is only cached/shown when it really is a PNG
// (signature + a well-formed IHDR: 13-byte chunk, width/height
// each 1..2^31-1, all inside the first 24 bytes), so an HTML
// error page -- or a header no decoder could ever open -- can
// never pose as a tile.
bool isPng(const QByteArray& body);

} // namespace weathermap
