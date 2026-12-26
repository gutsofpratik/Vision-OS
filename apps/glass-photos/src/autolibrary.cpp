#include "autolibrary.h"
#include "places.h"
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QVariantMap>
#include <algorithm>
#include <functional>
#include <cmath>

namespace GlassAutoLibrary {

QStringList imageExtensions() {
    return {QStringLiteral("jpg"), QStringLiteral("jpeg"),
            QStringLiteral("png"), QStringLiteral("webp"),
            QStringLiteral("gif"), QStringLiteral("bmp"),
            QStringLiteral("heic"), QStringLiteral("heif"),
            QStringLiteral("avif"), QStringLiteral("tif"),
            QStringLiteral("tiff")};
}
bool isPartialPath(const QString& path) {
    const QString lower = path.toLower();
    for (const char* suffix : {".crdownload", ".part", ".download",
                               ".tmp", ".partial", ".opdownload"})
        if (lower.endsWith(QLatin1String(suffix))) return true;
    return false;
}
bool isImagePath(const QString& path) {
    if (path.isEmpty() || isPartialPath(path)) return false;
    const QString ext = QFileInfo(path).suffix().toLower();
    return imageExtensions().contains(ext);
}

QStringList dedupeCandidates(const QVector<Candidate>& candidates) {
    auto better = [](const Candidate& a, const Candidate& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        if (a.path.size() != b.path.size())
            return a.path.size() < b.path.size();
        return a.path < b.path;
    };
    QVector<Candidate> live;
    for (const Candidate& c : candidates)
        if (!c.path.isEmpty()) live << c;
    // Backend batch808: identity is transitive, so group with
    // union-find instead of comparing each candidate only with
    // the kept winner. A Pictures symlink to Desktop/b.jpg whose
    // hash could not be read is the same photo as Desktop/b.jpg
    // (canonical path), which is the same photo as a readable
    // Downloads copy (content hash) -- but the old scan dropped
    // the Desktop row against the symlink, kept the symlink's
    // empty hash as the group's only identity, and then listed
    // the Downloads copy as a second photo. A late candidate
    // bridging two kept groups likewise merged only the first.
    QVector<int> parent(live.size());
    for (int i = 0; i < live.size(); ++i) parent[i] = i;
    std::function<int(int)> find = [&](int i) {
        int root = i;
        while (parent[root] != root) root = parent[root];
        while (parent[i] != root) {
            const int next = parent[i];
            parent[i] = root;
            i = next;
        }
        return root;
    };
    auto unite = [&](int a, int b) {
        a = find(a); b = find(b);
        if (a != b) parent[b] = a;
    };
    QHash<QString, int> byCanonical, byContent;
    for (int i = 0; i < live.size(); ++i) {
        const Candidate& c = live[i];
        if (!c.canonical.isEmpty()) {
            const auto it = byCanonical.constFind(c.canonical);
            if (it == byCanonical.constEnd())
                byCanonical.insert(c.canonical, i);
            else
                unite(i, it.value());
        }
        if (!c.hash.isEmpty() && c.size > 0) {
            const QString key = c.hash + QLatin1Char('\n')
                + QString::number(c.size);
            const auto it = byContent.constFind(key);
            if (it == byContent.constEnd())
                byContent.insert(key, i);
            else
                unite(i, it.value());
        }
    }
    QHash<int, int> winner; // group root -> live index
    for (int i = 0; i < live.size(); ++i) {
        const int root = find(i);
        const auto it = winner.constFind(root);
        if (it == winner.constEnd() || better(live[i], live[it.value()]))
            winner.insert(root, i);
    }
    QStringList out;
    for (const int i : winner) out << live[i].path;
    out.sort(Qt::CaseInsensitive);
    return out;
}

QString cleanLocationLabel(const QString& label) {
    QString out;
    out.reserve(qMin(label.size(), kMaxLocationLabelChars));
    for (const QChar c : label) {
        if (c.category() == QChar::Other_Control
            || c.category() == QChar::Other_Format)
            continue;
        out += c;
        if (out.size() >= kMaxLocationLabelChars) break;
    }
    return out.trimmed();
}
namespace {
// Real tombstone hashes are sha256 hex (duplicates.cpp); any
// other stored value can never match a candidate and is dropped
// rather than kept as a hash-only entry.
bool validTombstoneHash(const QString& hash) {
    if (hash.size() != 64) return false;
    for (const QChar c : hash)
        if (!c.isDigit() && !(c >= QLatin1Char('a')
                              && c <= QLatin1Char('f'))
            && !(c >= QLatin1Char('A') && c <= QLatin1Char('F')))
            return false;
    return true;
}
} // namespace

QVector<Tombstone> parseTombstones(const QByteArray& json, bool* ok) {
    QVector<Tombstone> out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (ok) *ok = doc.isArray();
    if (!doc.isArray()) return out;
    QSet<QString> seen;
    for (const QJsonValue& v : doc.array()) {
        if (out.size() >= kMaxTombstones) break;
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        if (!o.value(QStringLiteral("path")).isString()
            && !o.value(QStringLiteral("hash")).isString())
            continue;
        Tombstone t{o.value(QStringLiteral("path")).toString(),
                    o.value(QStringLiteral("hash")).toString()
                        .toLower()};
        if (t.path.size() > kMaxStorePathChars) continue;
        if (!validTombstoneHash(t.hash)) t.hash.clear();
        if (t.path.isEmpty() && t.hash.isEmpty()) continue;
        const QString key = t.path + QLatin1Char('\n') + t.hash;
        if (seen.contains(key)) continue;
        seen.insert(key);
        out << t;
    }
    return out;
}
QByteArray serializeTombstones(const QVector<Tombstone>& stones) {
    QJsonArray arr;
    for (const Tombstone& t : stones.mid(0, kMaxTombstones))
        arr.append(QJsonObject{{QStringLiteral("path"), t.path},
                               {QStringLiteral("hash"), t.hash}});
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);
}
bool isTombstoned(const QVector<Tombstone>& stones,
                  const QString& path, const QString& hash) {
    for (const Tombstone& t : stones) {
        if (!t.path.isEmpty() && t.path == path) return true;
        if (!hash.isEmpty() && !t.hash.isEmpty() && t.hash == hash)
            return true;
    }
    return false;
}

QHash<QString, UserLocation> parseUserLocations(const QByteArray& json,
                                                bool* ok) {
    QHash<QString, UserLocation> out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (ok) *ok = doc.isObject();
    if (!doc.isObject()) return out;
    const QJsonObject root = doc.object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (out.size() >= kMaxUserLocations) break;
        if (it.key().isEmpty()
            || it.key().size() > kMaxStorePathChars
            || !it.value().isObject())
            continue;
        const QJsonObject o = it.value().toObject();
        // Coordinates must be stored numbers: a string/bool lat
        // coerced to 0 invented an equator fix for a real lon.
        if (!o.value(QStringLiteral("lat")).isDouble()
            || !o.value(QStringLiteral("lon")).isDouble())
            continue;
        UserLocation loc{o.value(QStringLiteral("lat")).toDouble(),
                         o.value(QStringLiteral("lon")).toDouble(),
                         cleanLocationLabel(
                             o.value(QStringLiteral("label"))
                                 .toString())};
        if (!GlassPlaces::usable(loc.latitude, loc.longitude))
            continue;
        out.insert(it.key(), loc);
    }
    return out;
}
QByteArray serializeUserLocations(
    const QHash<QString, UserLocation>& locations) {
    QJsonObject root;
    QStringList keys = locations.keys();
    keys.sort();
    for (const QString& key : keys.mid(0, kMaxUserLocations)) {
        const UserLocation& loc = locations[key];
        if (!GlassPlaces::usable(loc.latitude, loc.longitude))
            continue;
        root.insert(key, QJsonObject{
            {QStringLiteral("lat"), loc.latitude},
            {QStringLiteral("lon"), loc.longitude},
            {QStringLiteral("label"),
             cleanLocationLabel(loc.label)}});
    }
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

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
    constexpr double kMax = 85.05112878;
    return lat < -kMax ? -kMax : lat > kMax ? kMax : lat;
}
QPointF worldPixel(double lat, double lon, int zoom) {
    const double world = double(kTileSize) * double(1 << clampZoom(zoom));
    const double x = (normalizeLongitude(lon) + 180.0) / 360.0 * world;
    const double latRad = clampLatitude(lat) * M_PI / 180.0;
    const double y = (1.0 - std::asinh(std::tan(latRad)) / M_PI)
                     / 2.0 * world;
    return QPointF(x, y);
}
void latLonForWorldPixel(double x, double y, int zoom,
                         double& lat, double& lon) {
    const double world = double(kTileSize) * double(1 << clampZoom(zoom));
    lon = normalizeLongitude(x / world * 360.0 - 180.0);
    const double n = M_PI * (1.0 - 2.0 * y / world);
    lat = clampLatitude(std::atan(std::sinh(n)) * 180.0 / M_PI);
}
namespace {
bool validTile(int z, int x, int y) {
    if (z < kMinZoom || z > kMaxZoom) return false;
    const int n = 1 << z;
    return x >= 0 && x < n && y >= 0 && y < n;
}
} // namespace
QVector<Tile> tilesFor(double lat, double lon, int zoom,
                       int width, int height) {
    QVector<Tile> tiles;
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0
        || width <= 0 || height <= 0
        || width > 8192 || height > 8192)
        return tiles;
    const int z = clampZoom(zoom);
    const int n = 1 << z;
    const QPointF centre = worldPixel(lat, lon, z);
    const double originX = centre.x() - width / 2.0;
    const double originY = centre.y() - height / 2.0;
    const int firstX = int(std::floor(originX / kTileSize));
    const int firstY = int(std::floor(originY / kTileSize));
    for (int ty = firstY; ty * double(kTileSize) - originY < height; ++ty) {
        if (ty < 0 || ty >= n) continue;
        for (int tx = firstX;
             tx * double(kTileSize) - originX < width; ++tx) {
            Tile t;
            t.z = z;
            t.x = ((tx % n) + n) % n;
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
    return body.size() >= 24
        && body.startsWith(QByteArray(signature, 8))
        && body.mid(12, 4) == QByteArrayLiteral("IHDR");
}
QPointF project(double lat, double lon, double clat, double clon,
                int zoom, int width, int height) {
    const QPointF p = worldPixel(lat, lon, zoom);
    const QPointF c = worldPixel(clat, clon, zoom);
    const double world = double(kTileSize) * double(1 << clampZoom(zoom));
    double dx = p.x() - c.x();
    // Shortest way around the antimeridian.
    if (dx > world / 2) dx -= world;
    if (dx < -world / 2) dx += world;
    return QPointF(width / 2.0 + dx, height / 2.0 + (p.y() - c.y()));
}

QVariantList clusterPins(const QVariantList& places, double clat,
                         double clon, int zoom, int width, int height,
                         double radiusPx) {
    struct Cluster {
        QVariantMap map;
        double x = 0, y = 0;
        int members = 0;
    };
    QVector<Cluster> clusters;
    for (const QVariant& v : places) {
        const QVariantMap place = v.toMap();
        const double lat = place.value(QStringLiteral("latitude")).toDouble();
        const double lon = place.value(QStringLiteral("longitude")).toDouble();
        if (!GlassPlaces::usable(lat, lon)) continue;
        const QPointF pt = project(lat, lon, clat, clon, zoom,
                                   width, height);
        if (pt.x() < -80 || pt.x() > width + 80
            || pt.y() < -80 || pt.y() > height + 80)
            continue;
        int hit = -1;
        for (int i = 0; i < clusters.size(); ++i) {
            const double dx = clusters[i].x - pt.x();
            const double dy = clusters[i].y - pt.y();
            if (dx * dx + dy * dy <= radiusPx * radiusPx) {
                hit = i;
                break;
            }
        }
        const int count = qMax(1, place.value(
            QStringLiteral("count")).toInt());
        if (hit < 0) {
            Cluster c;
            c.map = place;
            c.x = pt.x(); c.y = pt.y(); c.members = 1;
            clusters << c;
        } else {
            Cluster& c = clusters[hit];
            const int oldCount = qMax(1, c.map.value(
                QStringLiteral("count")).toInt());
            const int total = oldCount + count;
            const double newLat =
                (c.map.value(QStringLiteral("latitude")).toDouble()
                     * oldCount + lat * count) / total;
            // Unwrap across the antimeridian: neighbours at
            // 179.9 and -179.9 average near 180, never near 0.
            const double oldLon =
                c.map.value(QStringLiteral("longitude")).toDouble();
            const double newLon = normalizeLongitude(
                oldLon + normalizeLongitude(lon - oldLon)
                             * count / total);
            QStringList paths = c.map.value(
                QStringLiteral("paths")).toStringList();
            for (const QString& p : place.value(
                     QStringLiteral("paths")).toStringList())
                if (!paths.contains(p)) paths << p;
            c.map.insert(QStringLiteral("latitude"), newLat);
            c.map.insert(QStringLiteral("longitude"), newLon);
            c.map.insert(QStringLiteral("count"), total);
            c.map.insert(QStringLiteral("paths"), paths);
            c.map.insert(QStringLiteral("label"),
                         GlassPlaces::formatCoordinates(newLat, newLon));
            c.members += 1;
            const QPointF merged = project(newLat, newLon, clat, clon,
                                           zoom, width, height);
            c.x = merged.x(); c.y = merged.y();
        }
    }
    QVariantList out;
    for (const Cluster& c : clusters) {
        QVariantMap map = c.map;
        map.insert(QStringLiteral("x"), c.x);
        map.insert(QStringLiteral("y"), c.y);
        map.insert(QStringLiteral("clustered"), c.members > 1);
        map.insert(QStringLiteral("members"), c.members);
        out << map;
    }
    std::sort(out.begin(), out.end(),
              [](const QVariant& a, const QVariant& b) {
                  return a.toMap().value(QStringLiteral("count")).toInt()
                      > b.toMap().value(QStringLiteral("count")).toInt();
              });
    return out;
}

QVariantList parsePlaceSearch(const QByteArray& json) {
    QVariantList out;
    // Security batch406: this parses a remote (Nominatim) body.
    // Cap the input before QJsonDocument allocates for it, cap
    // how many entries are scanned (limit=8 is requested, so a
    // longer array is not a legitimate reply), and cap each
    // label handed to QML -- previously all three were unbounded
    // and only the 8-result output was limited.
    if (json.size() > 1024 * 1024) return out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    int scanned = 0;
    for (const QJsonValue& v : doc.array()) {
        if (++scanned > 64) break;
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        bool latOk = false, lonOk = false;
        const double lat = o.value(QStringLiteral("lat"))
                               .toString().toDouble(&latOk);
        const double lon = o.value(QStringLiteral("lon"))
                               .toString().toDouble(&lonOk);
        const QString label = o.value(
            QStringLiteral("display_name")).toString().trimmed()
            .left(512);
        if (!latOk || !lonOk || label.isEmpty()
            || !GlassPlaces::usable(lat, lon))
            continue;
        out << QVariantMap{{QStringLiteral("label"), label},
                           {QStringLiteral("latitude"), lat},
                           {QStringLiteral("longitude"), lon}};
        if (out.size() >= 8) break;
    }
    return out;
}

} // namespace GlassAutoLibrary
