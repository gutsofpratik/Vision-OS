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
    // batch808: identity is transitive. A Pictures symlink to
    // Desktop/b.jpg whose hash could not be read (empty) is the
    // same photo as Desktop/b.jpg (canonical), which is the same
    // photo as a readable Downloads copy (hash) -- one entry,
    // whichever order the scan met them in.
    auto transitive = dedupeCandidates({
        {"/home/moo/Pictures/link.jpg", "/home/moo/Desktop/b.jpg", 100, "", 0},
        {"/home/moo/Desktop/b.jpg", "/home/moo/Desktop/b.jpg", 100, "h1", 1},
        {"/home/moo/Downloads/copy.jpg", "/home/moo/Downloads/copy.jpg", 100, "h1", 2},
    });
    check(transitive.size() == 1
              && transitive.contains("/home/moo/Pictures/link.jpg"),
          "dedupe transitive canonical+hash collapses");
    auto bridged = dedupeCandidates({
        {"/home/moo/Downloads/copy.jpg", "/home/moo/Downloads/copy.jpg", 100, "h1", 2},
        {"/home/moo/Pictures/link.jpg", "/home/moo/Desktop/b.jpg", 100, "", 0},
        {"/home/moo/Desktop/b.jpg", "/home/moo/Desktop/b.jpg", 100, "h1", 1},
    });
    check(bridged.size() == 1
              && bridged.contains("/home/moo/Pictures/link.jpg"),
          "dedupe bridging candidate merges both groups");
    check(dedupeCandidates({
              {"/p/a.jpg", "/p/a.jpg", 100, "h1", 0},
              {"/p/b.jpg", "/p/b.jpg", 100, "h2", 0},
              {"/p/c.jpg", "/p/c.jpg", 200, "h1", 0},
          }).size() == 3,
          "dedupe distinct photos stay distinct");
    // Tombstones
    const QString hex64(64, QLatin1Char('a'));
    QVector<Tombstone> stones{{"/p/a.jpg", hex64}, {"/p/b.jpg", ""}};
    auto round = parseTombstones(serializeTombstones(stones));
    check(round.size() == 2, "tombstone roundtrip");
    check(isTombstoned(round, "/p/a.jpg", ""), "tombstone by path");
    check(isTombstoned(round, "/other/a.jpg", hex64), "tombstone by hash");
    check(!isTombstoned(round, "/p/c.jpg", "hc"), "not tombstoned");
    check(parseTombstones("junk").isEmpty(), "junk tombstones empty");
    check(parseTombstones("[{\"path\":\"\"},{\"hash\":\"" + QByteArray(64, 'b') + "\"}]").size() == 1,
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
    // Antimeridian: Fiji-side places either side of +/-180 are
    // neighbours on the map; their centroid must stay near 180,
    // not average to ~0 (Greenwich) and jump off the viewport.
    QVariantList fiji;
    fiji << QVariantMap{{"key", "w"}, {"label", "W"},
        {"latitude", -17.0}, {"longitude", 179.9},
        {"count", 2}, {"cover", "/p/w.jpg"},
        {"paths", QStringList{"/p/w.jpg", "/p/w2.jpg"}}};
    fiji << QVariantMap{{"key", "e"}, {"label", "E"},
        {"latitude", -17.0}, {"longitude", -179.9},
        {"count", 2}, {"cover", "/p/e.jpg"},
        {"paths", QStringList{"/p/e.jpg", "/p/e2.jpg"}}};
    auto fijiPins = clusterPins(fiji, -17.0, 179.9, 8, 1200, 800);
    check(fijiPins.size() == 1, "antimeridian places cluster");
    check(fijiPins.first().toMap().value("count").toInt() == 4,
          "antimeridian count summed");
    check(std::abs(std::abs(fijiPins.first().toMap()
                       .value("longitude").toDouble()) - 180.0) < 0.01,
          "antimeridian centroid stays near 180");
    check(std::abs(fijiPins.first().toMap().value("x").toDouble()
                   - 600.0) < 56.0,
          "antimeridian pin stays in viewport");
    check(!fijiPins.first().toMap().value("label").toString()
               .contains(", 0.00000"),
          "antimeridian label not Greenwich");
    // Weighted, reversed order: 3 at -179.8 + 1 at 179.9 -> -179.875.
    QVariantList fijiRev;
    fijiRev << QVariantMap{{"key", "e"}, {"label", "E"},
        {"latitude", -17.0}, {"longitude", -179.8},
        {"count", 3}, {"cover", "/p/e.jpg"},
        {"paths", QStringList{"/p/e.jpg"}}};
    fijiRev << QVariantMap{{"key", "w"}, {"label", "W"},
        {"latitude", -17.0}, {"longitude", 179.9},
        {"count", 1}, {"cover", "/p/w.jpg"},
        {"paths", QStringList{"/p/w.jpg"}}};
    auto revPins = clusterPins(fijiRev, -17.0, -179.8, 8, 1200, 800);
    check(revPins.size() == 1
          && std::abs(revPins.first().toMap()
                          .value("longitude").toDouble()
                      + 179.875) < 0.01,
          "antimeridian weighted centroid reversed");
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
    // Security batch406: remote place-search body is capped before
    // parse, labels capped, entry scan capped (limit=8 requested).
    {
        QByteArray huge = "[{\"display_name\":\"" + QByteArray(2*1024*1024, 'A')
            + "\",\"lat\":\"1\",\"lon\":\"2\"}]";
        check(parsePlaceSearch(huge).isEmpty(), "search oversize body rejected");
        QByteArray label = "[{\"display_name\":\"" + QByteArray(5000, 'B')
            + "\",\"lat\":\"1\",\"lon\":\"2\"}]";
        auto capped = parsePlaceSearch(label);
        check(capped.size() == 1
              && capped.first().toMap().value("label").toString().size() <= 512,
              "search label capped");
        QByteArray many = "[";
        for (int i = 0; i < 200; ++i) many += "{\"display_name\":\"\",\"lat\":\"x\",\"lon\":\"y\"},";
        many += "{\"display_name\":\"Late\",\"lat\":\"1\",\"lon\":\"2\"}]";
        check(parsePlaceSearch(many).isEmpty(), "search scan capped");
    }
    std::printf("%d checks, %s\n", checks,
                failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
