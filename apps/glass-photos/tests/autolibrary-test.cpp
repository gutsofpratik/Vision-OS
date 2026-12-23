// Harness: auto-library + Map pure logic (src/autolibrary.*).
#include "autolibrary.h"
#include <QVariantMap>
#include <cmath>
#include <cstdio>
static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
int main() {
    using namespace GlassAutoLibrary;
    // Extensions / partials
    check(isImagePath("/home/moo/Downloads/a.JPG"), "jpg download");
    check(isImagePath("/home/moo/Desktop/b.png"), "png desktop");
    check(isImagePath("/p/c.webp") && isImagePath("/p/d.gif"), "webp/gif");
    check(isImagePath("/p/e.heic") && isImagePath("/p/f.avif"), "heic/avif");
    check(!isImagePath("/p/g.txt"), "txt not image");
    check(!isImagePath("/p/h.jpg.crdownload"), "crdownload partial");
    check(!isImagePath("/p/i.png.part"), "part partial");
    check(!isImagePath(""), "empty path");
    check(isPartialPath("/p/x.download"), "download partial");
    // Dedupe
    auto deduped = dedupeCandidates({
        {"/home/moo/Downloads/a.jpg", "/home/moo/Downloads/a.jpg", 100, "h1", 2},
        {"/home/moo/Pictures/a.jpg", "/home/moo/Pictures/a.jpg", 100, "h1", 0},
        {"/home/moo/Desktop/b.jpg", "/home/moo/Desktop/b.jpg", 200, "h2", 1},
        {"/home/moo/Pictures/link.jpg", "/home/moo/Desktop/b.jpg", 200, "", 0},
        {"/home/moo/Pictures/c.jpg", "/home/moo/Pictures/c.jpg", 300, "", 0},
        {"/home/moo/Downloads/c.jpg", "/home/moo/Downloads/c.jpg", 300, "", 2},
    });
    check(deduped.size() == 4, "dedupe hash+canonical collapses");
    check(deduped.contains("/home/moo/Pictures/a.jpg"), "Pictures copy wins");
    check(!deduped.contains("/home/moo/Downloads/a.jpg"), "download dup dropped");
    check(deduped.contains("/home/moo/Pictures/link.jpg"), "canonical winner priority");
    check(dedupeCandidates({}).isEmpty(), "dedupe empty");
    // Tombstones
    QVector<Tombstone> stones{{"/p/a.jpg", "ha"}, {"/p/b.jpg", ""}};
    auto round = parseTombstones(serializeTombstones(stones));
    check(round.size() == 2, "tombstone roundtrip");
    check(isTombstoned(round, "/p/a.jpg", ""), "tombstone by path");
    check(isTombstoned(round, "/other/a.jpg", "ha"), "tombstone by hash");
    check(!isTombstoned(round, "/p/c.jpg", "hc"), "not tombstoned");
    check(parseTombstones("junk").isEmpty(), "junk tombstones empty");
    check(parseTombstones("[{\"path\":\"\"},{\"hash\":\"x\"}]").size() == 1,
          "empty tombstone dropped");
    // User locations
    QHash<QString, UserLocation> locs;
    locs.insert("/p/a.jpg", {19.076, 72.8777, "Mumbai"});
    locs.insert("/p/bad.jpg", {0, 0, "nowhere"});
    auto locRound = parseUserLocations(serializeUserLocations(locs));
    check(locRound.size() == 1, "user location roundtrip drops 0,0");
    check(locRound.value("/p/a.jpg").label == "Mumbai", "label kept");
    check(parseUserLocations("[]").isEmpty(), "junk locations empty");
    // Tile math
    check(clampZoom(1) == kMinZoom && clampZoom(99) == kMaxZoom, "zoom clamp");
    check(std::abs(normalizeLongitude(181) + 179) < 1e-9, "lon wrap");
    check(clampLatitude(90) < 86, "lat clamp");
    auto tiles = tilesFor(19.076, 72.8777, 12, 1024, 768);
    check(!tiles.isEmpty(), "tiles laid out");
    bool tilesValid = true;
    for (auto& t : tiles) tilesValid &= !tileUrl(t.z, t.x, t.y).isEmpty();
    check(tilesValid, "tile urls valid");
    check(tileUrl(12, -1, 0).isEmpty(), "invalid tile url empty");
    check(tileCachePath(12, 1, 2) == "12/1/2.png", "cache path");
    check(tilesFor(200, 0, 12, 800, 600).isEmpty(), "bad lat no tiles");
    check(tilesFor(19, 72, 12, 0, 600).isEmpty(), "zero width no tiles");
    // Project / inverse
    auto centre = project(19.076, 72.8777, 19.076, 72.8777, 12, 1000, 800);
    check(std::abs(centre.x() - 500) < 0.01
          && std::abs(centre.y() - 400) < 0.01, "centre projects centre");
    auto wp = worldPixel(28.6139, 77.2090, 14);
    double lat = 0, lon = 0;
    latLonForWorldPixel(wp.x(), wp.y(), 14, lat, lon);
    check(std::abs(lat - 28.6139) < 1e-6, "inverse lat");
    check(std::abs(lon - 77.2090) < 1e-6, "inverse lon");
    // PNG sniff
    QByteArray png("\x89PNG\r\n\x1a\n", 8);
    png += QByteArray(4, '\0'); png += "IHDR"; png += QByteArray(8, '\0');
    check(isPng(png), "png sniff ok");
    check(!isPng("<html>error</html> padding padding"), "html not png");
    // Clustering
    QVariantList places;
    places << QVariantMap{{"key", "a"}, {"label", "A"},
        {"latitude", 19.076}, {"longitude", 72.8777},
        {"count", 3}, {"cover", "/p/a.jpg"},
        {"paths", QStringList{"/p/a.jpg", "/p/b.jpg", "/p/c.jpg"}}};
    places << QVariantMap{{"key", "b"}, {"label", "B"},
        {"latitude", 19.0765}, {"longitude", 72.8782},
        {"count", 2}, {"cover", "/p/d.jpg"},
        {"paths", QStringList{"/p/d.jpg", "/p/e.jpg"}}};
    places << QVariantMap{{"key", "c"}, {"label", "C"},
        {"latitude", -33.8688}, {"longitude", 151.2093},
        {"count", 1}, {"cover", "/p/f.jpg"},
        {"paths", QStringList{"/p/f.jpg"}}};
    auto pins = clusterPins(places, 19.076, 72.8777, 10, 1200, 800);
    check(pins.size() == 1, "nearby cluster, far offscreen dropped");
    check(pins.first().toMap().value("count").toInt() == 5,
          "cluster count summed");
    check(pins.first().toMap().value("clustered").toBool(),
          "clustered flag");
    check(pins.first().toMap().value("paths").toStringList().size() == 5,
          "cluster paths unioned");
    auto pinsZoom = clusterPins(places, 19.076, 72.8777, 18, 1200, 800);
    check(pinsZoom.size() == 2, "zoom in splits cluster");
    check(clusterPins({}, 19, 72, 10, 800, 600).isEmpty(), "no places no pins");
    // Place search parse
    auto results = parsePlaceSearch(
        "[{\"display_name\":\"Pune, Maharashtra, India\","
        "\"lat\":\"18.5204\",\"lon\":\"73.8567\"},"
        "{\"display_name\":\"Bad\",\"lat\":\"x\",\"lon\":\"1\"},"
        "{\"display_name\":\"\",\"lat\":\"1\",\"lon\":\"2\"}]");
    check(results.size() == 1, "search parse drops junk");
    check(results.first().toMap().value("label").toString()
              .contains("Pune"), "search label");
    check(std::abs(results.first().toMap()
                       .value("latitude").toDouble() - 18.5204) < 1e-9,
          "search lat");
    check(parsePlaceSearch("junk").isEmpty(), "search junk empty");
    std::printf("%d checks, %s\n", checks,
                failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
