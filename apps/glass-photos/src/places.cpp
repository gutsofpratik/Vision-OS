#include "places.h"
#include <QHash>
#include <QSet>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

namespace GlassPlaces {

bool usable(double latitude, double longitude) {
    return std::isfinite(latitude) && std::isfinite(longitude)
        && latitude >= -90.0 && latitude <= 90.0
        && longitude >= -180.0 && longitude <= 180.0
        && !(latitude == 0.0 && longitude == 0.0);
}

QString formatCoordinates(double latitude, double longitude) {
    return QStringLiteral("%1° %2, %3° %4")
        .arg(QString::number(std::abs(latitude), 'f', 5),
             latitude < 0 ? QStringLiteral("S") : QStringLiteral("N"),
             QString::number(std::abs(longitude), 'f', 5),
             longitude < 0 ? QStringLiteral("W") : QStringLiteral("E"));
}

QVariantList groupPlaces(const QList<Located>& located,
                         double cellDegrees) {
    // A cell finer than ~0.1 m is not a place grid, and the
    // cell-index casts below would overflow on absurd values.
    if (!(cellDegrees >= 1e-6) || !std::isfinite(cellDegrees))
        cellDegrees = 0.01;
    // The longitude cells touching the dateline from either
    // side are neighbours on the ground (Fiji, Tonga,
    // Chukotka): photos metres apart at 179.9999 and
    // -179.9999 are one place, not two. The easternmost cell
    // therefore folds into the westernmost; every other cell
    // boundary is exactly where it was.
    const long long westCell = static_cast<long long>(
        std::floor(-180.0 / cellDegrees));
    const long long eastCell = static_cast<long long>(
        std::ceil(180.0 / cellDegrees)) - 1;
    struct Acc {
        QStringList paths;
        double latSum = 0, lonSum = 0;
        double refLon = 0; // first member, for seam unwrapping
    };
    QHash<QString, Acc> byCell;
    QStringList order; // first-seen, for stable ties before sorting
    QSet<QString> seen;
    for (const Located& item : located) {
        if (item.path.isEmpty() || seen.contains(item.path)
            || !usable(item.latitude, item.longitude))
            continue;
        seen.insert(item.path);
        // +180 and -180 are the same meridian; one spelling
        // must not split a place (or its centroid) in two.
        const double lon =
            item.longitude == 180.0 ? -180.0 : item.longitude;
        const long long latCell =
            static_cast<long long>(std::floor(item.latitude / cellDegrees));
        long long lonCell =
            static_cast<long long>(std::floor(lon / cellDegrees));
        if (lonCell == eastCell && eastCell != westCell)
            lonCell = westCell;
        const QString key = QStringLiteral("%1,%2").arg(latCell).arg(lonCell);
        if (!byCell.contains(key)) order << key;
        Acc& acc = byCell[key];
        if (acc.paths.isEmpty()) acc.refLon = lon;
        // Unwrap across the seam before averaging, or the
        // centroid of 179.9999 and -179.9999 lands near
        // Greenwich instead of on the dateline.
        double unwrapped = lon;
        while (unwrapped - acc.refLon > 180.0) unwrapped -= 360.0;
        while (acc.refLon - unwrapped > 180.0) unwrapped += 360.0;
        acc.paths << item.path;
        acc.latSum += item.latitude;
        acc.lonSum += unwrapped;
    }
    QVariantList out;
    for (const QString& key : order) {
        const Acc& acc = byCell[key];
        const double lat = acc.latSum / acc.paths.size();
        double lon = acc.lonSum / acc.paths.size();
        while (lon > 180.0) lon -= 360.0;
        while (lon < -180.0) lon += 360.0;
        out << QVariantMap{
            {QStringLiteral("key"), key},
            {QStringLiteral("label"), formatCoordinates(lat, lon)},
            {QStringLiteral("latitude"), lat},
            {QStringLiteral("longitude"), lon},
            {QStringLiteral("count"), acc.paths.size()},
            {QStringLiteral("cover"), acc.paths.first()},
            {QStringLiteral("paths"), acc.paths}};
    }
    std::sort(out.begin(), out.end(),
              [](const QVariant& a, const QVariant& b) {
                  const QVariantMap am = a.toMap(), bm = b.toMap();
                  const int ac = am.value(QStringLiteral("count")).toInt();
                  const int bc = bm.value(QStringLiteral("count")).toInt();
                  if (ac != bc) return ac > bc;
                  return am.value(QStringLiteral("label")).toString()
                      < bm.value(QStringLiteral("label")).toString();
              });
    return out;
}

} // namespace GlassPlaces
