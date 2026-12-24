// Harness: Map places grouping (src/places.*). Pure logic, no GUI:
// coordinate validation (incl. the 0,0 "no fix" sentinel),
// hemisphere formatting, ~1 km cell grouping, centroid labels,
// count ordering, duplicate/unusable drops.
#include "places.h"
#include <QVariantMap>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main() {
    using namespace GlassPlaces;
    check(usable(19.076, 72.8777), "Mumbai usable");
    check(usable(-33.86, 151.21), "Sydney usable");
    check(!usable(0, 0), "0,0 no-fix sentinel rejected");
    check(usable(0, 72.8), "equator with longitude usable");
    check(!usable(91, 0) && !usable(0, 181), "out of range rejected");
    check(!usable(qQNaN(), 10), "NaN rejected");
    check(formatCoordinates(19.076, 72.8777)
              == QStringLiteral("19.07600° N, 72.87770° E"),
          "N/E formatting");
    check(formatCoordinates(-33.8688, -70.6693)
              == QStringLiteral("33.86880° S, 70.66930° W"),
          "S/W formatting");

    const QVariantList places = groupPlaces({
        {"/p/a.jpg", 19.0760, 72.8777},
        {"/p/b.jpg", 19.0764, 72.8779},   // same ~1 km cell as a
        {"/p/c.jpg", 19.1200, 72.9100},   // different cell
        {"/p/d.jpg", -33.8688, 151.2093}, // Sydney
        {"/p/a.jpg", 19.0760, 72.8777},   // duplicate path
        {"/p/e.jpg", 0, 0},               // no fix
        {"", 19.0, 72.0},                 // empty path
        {"/p/f.jpg", 200, 72.0},          // impossible latitude
    });
    check(places.size() == 3, "three places from eight inputs");
    const QVariantMap first = places.first().toMap();
    check(first.value("count").toInt() == 2
              && first.value("cover").toString() == "/p/a.jpg",
          "largest place first, cover is first photo");
    check(first.value("paths").toStringList()
              == QStringList({"/p/a.jpg", "/p/b.jpg"}),
          "cell members in input order, duplicate dropped");
    const double lat = first.value("latitude").toDouble();
    check(lat > 19.0761 && lat < 19.0763, "centroid latitude averaged");
    check(first.value("label").toString().contains("N,")
              && first.value("label").toString().contains("E"),
          "label carries hemispheres");
    bool sydney = false;
    for (const QVariant& v : places)
        sydney = sydney
            || v.toMap().value("label").toString().contains("S,");
    check(sydney, "southern place present");
    check(groupPlaces({}).isEmpty(), "empty input, empty places");
    // A finer cell splits neighbours the default cell joins.
    check(groupPlaces({{"/p/a.jpg", 19.0760, 72.8777},
                       {"/p/b.jpg", 19.0764, 72.8779}},
                      0.0001)
                  .size()
              == 2,
          "finer cell splits the pair");
    // Invalid cell size falls back to the default, never crashes.
    check(groupPlaces({{"/p/a.jpg", 19.0760, 72.8777}}, 0).size() == 1,
          "zero cell falls back");
    // Dateline (batch578): neighbours either side of the seam
    // are one place, its centroid stays on the seam, and the
    // exact meridian written +180 / -180 does not split.
    const QVariantList seam = groupPlaces({
        {"/p/east.jpg", -17.7134, 179.9999},
        {"/p/west.jpg", -17.7134, -179.9999},
    });
    check(seam.size() == 1
              && seam.first().toMap().value("count").toInt() == 2,
          "dateline neighbours share one place");
    const double seamLon =
        seam.first().toMap().value("longitude").toDouble();
    check(seamLon > 179.999 || seamLon < -179.999,
          "seam centroid on the dateline, not Greenwich");
    check(groupPlaces({{"/p/a.jpg", -17.7134, 180.0},
                       {"/p/b.jpg", -17.7134, -180.0}})
                  .size()
              == 1,
          "+180 and -180 are one place");
    check(groupPlaces({{"/p/a.jpg", -17.7134, 179.90},
                       {"/p/b.jpg", -17.7134, -179.90}})
                  .size()
              == 2,
          "far either side of seam stays two places");
    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
