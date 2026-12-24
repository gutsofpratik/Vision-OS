// Harness for src/maptiles.* — the Air Quality Map must centre on the
// place's real coordinates, wrap across the antimeridian, clamp at
// the Mercator pole limit instead of inventing tiles past it, reject
// invalid input, and only ever address/cache real OSM tile PNGs.
#include "maptiles.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>
#include <limits>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static bool near(double a, double b, double eps = 0.01) {
    return std::abs(a - b) <= eps;
}

using namespace weathermap;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Zoom clamping to the supported range.
    check(clampZoom(0) == kMinZoom, "zoom below range clamps up");
    check(clampZoom(99) == kMaxZoom, "zoom above range clamps down");
    check(clampZoom(kDefaultZoom) == kDefaultZoom, "default zoom kept");

    // Longitude normalisation, incl. the antimeridian seam itself.
    check(near(normalizeLongitude(73.86), 73.86), "ordinary lon kept");
    check(near(normalizeLongitude(181.0), -179.0), "181 wraps to -179");
    check(near(normalizeLongitude(-181.0), 179.0), "-181 wraps to 179");
    check(near(normalizeLongitude(180.0), -180.0), "180 is the -180 seam");
    check(near(normalizeLongitude(540.0), -180.0), "540 wraps to seam");

    // Latitude clamping at the Mercator limit.
    check(near(clampLatitude(18.52), 18.52), "ordinary lat kept");
    check(near(clampLatitude(90.0), kMaxLatitude), "north pole clamped");
    check(near(clampLatitude(-90.0), -kMaxLatitude), "south pole clamped");

    // World pixels: equator/prime meridian is the world centre.
    QPointF origin = worldPixel(0, 0, 3);
    check(near(origin.x(), 1024) && near(origin.y(), 1024),
          "0,0 at z3 is world centre (1024,1024)");
    QPointF nw = worldPixel(kMaxLatitude, -180, 2);
    check(near(nw.x(), 0) && near(nw.y(), 0, 0.5),
          "Mercator NW corner is (0,0)");
    // Pune (18.5204, 73.8567) at z10 sits in tile x=722, y=458.
    QPointF pune = worldPixel(18.5204, 73.8567, 10);
    check(int(pune.x()) / kTileSize == 722, "Pune z10 tile x is 722");
    check(int(pune.y()) / kTileSize == 458, "Pune z10 tile y is 458");

    // A 256x256 viewport on 0,0 at z1 straddles all four tiles.
    QVector<Tile> quad = tilesFor(0, 0, 1, 256, 256);
    // z1 is below kMinZoom, so it clamps to z3: still 2x2 tiles.
    check(quad.size() == 4, "centred viewport straddles 4 tiles");
    check(quad.first().z == kMinZoom, "viewport zoom clamped");
    check(near(quad.first().left, -128) && near(quad.first().top, -128),
          "first tile offset is -128,-128");
    check(quad.at(1).x == quad.first().x + 1
              && quad.at(2).y == quad.first().y + 1,
          "tiles are row-major neighbours");

    // The place is the viewport centre: its tile contains the centre.
    QVector<Tile> view = tilesFor(18.5204, 73.8567, 10, 480, 140);
    check(!view.isEmpty(), "Pune viewport has tiles");
    bool centreCovered = false, puneTilePresent = false;
    for (const Tile& t : view) {
        if (t.left <= 240 && 240 < t.left + kTileSize
            && t.top <= 70 && 70 < t.top + kTileSize)
            centreCovered = true;
        if (t.x == 722 && t.y == 458) puneTilePresent = true;
        check(t.z == 10 && t.x >= 0 && t.x < 1024
                  && t.y >= 0 && t.y < 1024,
              "every tile address is inside the z10 grid");
    }
    check(centreCovered, "viewport centre is covered by a tile");
    check(puneTilePresent, "the place's own tile is in the viewport");

    // Antimeridian: centred just west of the seam, tiles wrap to x=0.
    QVector<Tile> seam = tilesFor(0, 179.9, 3, 512, 256);
    bool hasLast = false, hasFirst = false;
    for (const Tile& t : seam) {
        if (t.x == 7) hasLast = true;
        if (t.x == 0) hasFirst = true;
    }
    check(hasLast && hasFirst, "antimeridian viewport wraps x 7 -> 0");

    // Near the pole, rows past the world edge are omitted, not faked.
    QVector<Tile> polar = tilesFor(89.0, 0, 3, 256, 512);
    check(!polar.isEmpty(), "polar viewport still has real tiles");
    for (const Tile& t : polar)
        check(t.y >= 0 && t.y < 8, "no tile row past the pole");

    // Invalid input yields no tiles (the UI then says so honestly).
    const double nan = std::numeric_limits<double>::quiet_NaN();
    check(tilesFor(nan, 0, 10, 256, 256).isEmpty(), "NaN lat rejected");
    check(tilesFor(0, nan, 10, 256, 256).isEmpty(), "NaN lon rejected");
    check(tilesFor(91, 0, 10, 256, 256).isEmpty(), "lat 91 rejected");
    check(tilesFor(-91, 0, 10, 256, 256).isEmpty(), "lat -91 rejected");
    check(tilesFor(0, 0, 10, 0, 256).isEmpty(), "zero width rejected");
    check(tilesFor(0, 0, 10, 256, -1).isEmpty(), "negative height rejected");
    check(tilesFor(0, 0, 10, 99999, 256).isEmpty(), "absurd width rejected");

    // Tile addressing: exact URL/cache path, invalid ones refused.
    check(tileUrl(10, 722, 458)
              == QStringLiteral(
                     "https://tile.openstreetmap.org/10/722/458.png"),
          "Pune tile URL is exact");
    check(tileCachePath(10, 722, 458) == QStringLiteral("10/722/458.png"),
          "cache path is z/x/y.png");
    check(tileUrl(2, 0, 0).isEmpty(), "zoom below range has no URL");
    check(tileUrl(17, 0, 0).isEmpty(), "zoom above range has no URL");
    check(tileUrl(10, 1024, 0).isEmpty(), "x past grid has no URL");
    check(tileUrl(10, 0, -1).isEmpty(), "negative y has no URL");
    check(tileCachePath(10, -1, 0).isEmpty(), "negative x has no path");

    // Only a real PNG body may be cached/shown as a tile. A real
    // IHDR chunk is 13 bytes: width, height (each 1..2^31-1),
    // then bit depth / colour type / compression / filter /
    // interlace. batch398: the old fixture itself was length 0
    // with 0x0 dimensions -- not a PNG at all, yet accepted and
    // cached as a usable tile for 30 days (blank, never refetched).
    auto pngHeader = [](quint32 ihdrLen, quint32 w, quint32 h) {
        QByteArray b("\x89PNG\r\n\x1a\n", 8);
        auto be32 = [&b](quint32 v) {
            b += char(v >> 24); b += char(v >> 16);
            b += char(v >> 8);  b += char(v);
        };
        be32(ihdrLen);
        b += QByteArrayLiteral("IHDR");
        be32(w); be32(h);
        b += QByteArray("\x08\x02\x00\x00\x00", 5);
        return b;
    };
    const QByteArray png = pngHeader(13, 256, 256);
    check(isPng(png), "PNG signature + valid IHDR accepted");
    check(isPng(png.left(24)),
          "24-byte cache prefix of a real tile accepted");
    check(!isPng(pngHeader(0, 0, 0)),
          "IHDR length 0 with 0x0 dimensions rejected");
    check(!isPng(pngHeader(12, 256, 256)),
          "IHDR length other than 13 rejected");
    check(!isPng(pngHeader(13, 0, 256)), "zero width rejected");
    check(!isPng(pngHeader(13, 256, 0)), "zero height rejected");
    check(!isPng(pngHeader(13, 0x80000000u, 256)),
          "width past PNG 2^31-1 limit rejected");
    check(!isPng(QByteArrayLiteral("<html>blocked</html>....")),
          "HTML error page rejected");
    check(!isPng(QByteArray()), "empty body rejected");
    check(!isPng(png.left(12)), "truncated PNG rejected");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
