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
    if (!(cellDegrees > 0) || !std::isfinite(cellDegrees))
        cellDegrees = 0.01;
    struct Acc {
        QStringList paths;
        double latSum = 0, lonSum = 0;
    };
    QHash<QString, Acc> byCell;
    QStringList order; // first-seen, for stable ties before sorting
    QSet<QString> seen;
    for (const Located& item : located) {
        if (item.path.isEmpty() || seen.contains(item.path)
            || !usable(item.latitude, item.longitude))
            continue;
        seen.insert(item.path);
        const long long latCell =
            static_cast<long long>(std::floor(item.latitude / cellDegrees));
        const long long lonCell =
            static_cast<long long>(std::floor(item.longitude / cellDegrees));
        const QString key = QStringLiteral("%1,%2").arg(latCell).arg(lonCell);
        if (!byCell.contains(key)) order << key;
        Acc& acc = byCell[key];
        acc.paths << item.path;
        acc.latSum += item.latitude;
        acc.lonSum += item.longitude;
    }
    QVariantList out;
    for (const QString& key : order) {
        const Acc& acc = byCell[key];
        const double lat = acc.latSum / acc.paths.size();
        const double lon = acc.lonSum / acc.paths.size();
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
