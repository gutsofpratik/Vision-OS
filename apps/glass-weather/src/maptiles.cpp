#include "maptiles.h"
#include <cmath>

namespace weathermap {
namespace {
bool validTile(int z, int x, int y) {
    if (z < kMinZoom || z > kMaxZoom) return false;
    const int n = 1 << z;
    return x >= 0 && x < n && y >= 0 && y < n;
}
} // namespace

int clampZoom(int zoom) {
    return zoom < kMinZoom ? kMinZoom
         : zoom > kMaxZoom ? kMaxZoom : zoom;
}

double normalizeLongitude(double lon) {
    if (!std::isfinite(lon)) return lon;
    double wrapped = std::fmod(lon + 180.0, 360.0);
    if (wrapped < 0) wrapped += 360.0;
    return wrapped - 180.0;
}

double clampLatitude(double lat) {
    return lat < -kMaxLatitude ? -kMaxLatitude
         : lat > kMaxLatitude ? kMaxLatitude : lat;
}

QPointF worldPixel(double lat, double lon, int zoom) {
    const double world = double(kTileSize) * double(1 << clampZoom(zoom));
    const double x = (normalizeLongitude(lon) + 180.0) / 360.0 * world;
    const double latRad = clampLatitude(lat) * M_PI / 180.0;
    const double y = (1.0 - std::asinh(std::tan(latRad)) / M_PI)
                     / 2.0 * world;
    return QPointF(x, y);
}

QVector<Tile> tilesFor(double lat, double lon, int zoom,
                       int width, int height) {
    QVector<Tile> tiles;
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0
        || width <= 0 || height <= 0
        || width > 4096 || height > 4096)
        return tiles;
    const int z = clampZoom(zoom);
    const int n = 1 << z;
    const QPointF centre = worldPixel(lat, lon, z);
    const double originX = centre.x() - width / 2.0;
    const double originY = centre.y() - height / 2.0;
    const int firstX = int(std::floor(originX / kTileSize));
    const int firstY = int(std::floor(originY / kTileSize));
    for (int ty = firstY; ty * double(kTileSize) - originY < height; ++ty) {
        if (ty < 0 || ty >= n) continue; // past a pole: leave blank
        for (int tx = firstX;
             tx * double(kTileSize) - originX < width; ++tx) {
            Tile t;
            t.z = z;
            t.x = ((tx % n) + n) % n; // wrap across the antimeridian
            t.y = ty;
            t.left = tx * double(kTileSize) - originX;
            t.top = ty * double(kTileSize) - originY;
            tiles << t;
        }
    }
    return tiles;
}

QString tileUrl(int z, int x, int y) {
    if (!validTile(z, x, y)) return QString();
    return QStringLiteral("https://tile.openstreetmap.org/%1/%2/%3.png")
        .arg(z).arg(x).arg(y);
}

QString tileCachePath(int z, int x, int y) {
    if (!validTile(z, x, y)) return QString();
    return QStringLiteral("%1/%2/%3.png").arg(z).arg(x).arg(y);
}

bool isPng(const QByteArray& body) {
    static const char signature[] = "\x89PNG\r\n\x1a\n";
    if (body.size() < 24
        || !body.startsWith(QByteArray(signature, 8))
        || body.mid(12, 4) != QByteArrayLiteral("IHDR"))
        return false;
    // The first 24 bytes also carry the IHDR chunk length and
    // the image dimensions (the cache check reads only this
    // prefix). A real IHDR is exactly 13 bytes with width and
    // height each in 1..2^31-1; anything else is not a PNG,
    // however the signature/IHDR bytes line up, and must not be
    // cached as a usable tile.
    const auto be32 = [&body](int at) {
        return (quint32(quint8(body[at])) << 24)
             | (quint32(quint8(body[at + 1])) << 16)
             | (quint32(quint8(body[at + 2])) << 8)
             | quint32(quint8(body[at + 3]));
    };
    const quint32 width = be32(16), height = be32(20);
    return be32(8) == 13
        && width >= 1 && width <= 0x7fffffffu
        && height >= 1 && height <= 0x7fffffffu;
}

} // namespace weathermap
