#pragma once
#include <QString>
#include <QVariantList>

// Places grouping for the Map section (macOS Photos grammar, honest
// scope): photos carrying real GPS EXIF are grouped into places by
// a ~1 km grid cell; there are no map tiles and no place names are
// invented -- a place is labelled by its centroid coordinates.
// Pure QtCore logic so tests/places-test.cpp can exercise it
// headlessly; the backend feeds it EXIF coordinates only.
namespace GlassPlaces {

struct Located {
    QString path;
    double latitude = 0;  // signed decimal degrees
    double longitude = 0;
};

// A coordinate pair is usable only inside the real ranges and not
// exactly 0,0 -- cameras/phones write 0,0 for "no fix", and
// plotting that as the Gulf of Guinea would be a fabrication.
bool usable(double latitude, double longitude);

// "19.07600° N, 72.87770° E" (sign folded into the hemisphere).
QString formatCoordinates(double latitude, double longitude);

// Group located photos into places. Two photos share a place when
// their coordinates fall in the same grid cell of `cellDegrees`
// (default 0.01, roughly 1.1 km of latitude). Each result map:
// {key, label, latitude, longitude (centroid), count, cover,
// paths}. Sorted by count descending, then label. Unusable
// coordinates and empty/duplicate paths are dropped, never
// guessed at. The grid wraps at the dateline: the cells
// touching +180 and -180 are one place, and its centroid is
// averaged across the seam, never through Greenwich.
QVariantList groupPlaces(const QList<Located>& located,
                         double cellDegrees = 0.01);

} // namespace GlassPlaces
