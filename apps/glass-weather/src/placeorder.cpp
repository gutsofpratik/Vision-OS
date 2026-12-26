#include "placeorder.h"
#include <algorithm>
#include <cmath>

namespace weatherplaces {

bool isPinned(const QVariantMap& place) {
    return place.value(QStringLiteral("pinned")).toBool();
}

bool canMove(int count, int index, int delta) {
    if (delta == 0 || index < 0 || index >= count) return false;
    // Widen before adding: a raw INT_MAX/INT_MIN delta (the
    // Q_INVOKABLE movePlaceBy forwards caller ints) overflowed
    // signed int here — UB before the bounds check could reject it.
    const long long to = static_cast<long long>(index) + delta;
    return to >= 0 && to < count;
}

bool movePlace(QVariantList& places, int& selected, int from, int to) {
    const int count = int(places.size());
    if (from < 0 || from >= count || to < 0 || to >= count || from == to)
        return false;
    // Pinned places stay above unpinned ones: reorder within a
    // group, pin/unpin to cross the boundary.
    if (isPinned(places.at(from).toMap())
        != isPinned(places.at(to).toMap()))
        return false;
    places.move(from, to);
    if (selected == from) {
        selected = to; // selection follows the moved place
    } else if (from < selected && to >= selected) {
        --selected; // a place before it moved to at/after it
    } else if (from > selected && to <= selected) {
        ++selected; // a place after it moved to at/before it
    }
    return true;
}

namespace {
// Backend batch1043: the old trim+left(40) cut UTF-16 units,
// so a nickname with an emoji at the cap stored a lone high
// surrogate (persisted to places.json, corrupted on reload),
// a base letter whose combining mark fell past the cap changed
// letter, and newline/control/bidi characters reached the
// sidebar verbatim -- an invisible-only nickname (U+202E)
// even hid the geocoded name behind a blank row. Clean like a
// label: whitespace (incl. newlines) collapses to one space,
// controls and format characters (bidi overrides/isolates,
// ZWSP, BOM) drop -- ZWJ/ZWNJ stay, Indic/Persian names need
// them -- lone surrogates drop, and the 40-unit cap never
// splits a surrogate pair, a base+marks grapheme, a ZWJ
// sequence, or a flag pair.
QString cleanNickname(const QString& raw) {
    QString out;
    bool pendingSpace = false;
    for (int i = 0; i < raw.size(); ++i) {
        const QChar c = raw.at(i);
        if (c.isHighSurrogate()) {
            if (i + 1 >= raw.size()
                    || !raw.at(i + 1).isLowSurrogate())
                continue; // lone surrogate: not text
            if (pendingSpace) { out += QLatin1Char(' '); pendingSpace = false; }
            out += c;
            out += raw.at(++i);
            continue;
        }
        if (c.isLowSurrogate()) continue;
        if (c.isSpace()) {
            pendingSpace = !out.isEmpty();
            continue;
        }
        const QChar::Category cat = c.category();
        if (cat == QChar::Other_Control) continue;
        if (cat == QChar::Other_Format
                && c != QChar(0x200C) && c != QChar(0x200D))
            continue;
        if (pendingSpace) { out += QLatin1Char(' '); pendingSpace = false; }
        out += c;
    }
    if (out.size() > 40) {
        int cut = 40;
        // A dropped combining mark / emoji modifier orphans the
        // grapheme before the cut: drop that grapheme whole.
        const QChar dropped = out.at(cut);
        const QChar::Category dcat = dropped.category();
        bool orphan = dcat == QChar::Mark_NonSpacing
            || dcat == QChar::Mark_SpacingCombining
            || dcat == QChar::Mark_Enclosing;
        if (!orphan && dropped.isHighSurrogate()
                && cut + 1 < out.size()) {
            const char32_t cp = QChar::surrogateToUcs4(
                dropped, out.at(cut + 1));
            orphan = QChar::category(cp) == QChar::Symbol_Modifier
                || (cp >= 0x1F1E6 && cp <= 0x1F1FF
                    && cut >= 2
                    && out.at(cut - 2).isHighSurrogate()
                    && QChar::surrogateToUcs4(out.at(cut - 2),
                                              out.at(cut - 1))
                           >= 0x1F1E6
                    && QChar::surrogateToUcs4(out.at(cut - 2),
                                              out.at(cut - 1))
                           <= 0x1F1FF);
        }
        if (orphan) {
            while (cut > 0) {
                const QChar::Category kcat =
                    out.at(cut - 1).category();
                if (kcat == QChar::Mark_NonSpacing
                        || kcat == QChar::Mark_SpacingCombining
                        || kcat == QChar::Mark_Enclosing) {
                    --cut;
                    continue;
                }
                // Drop the base code point (1 or 2 units).
                cut -= (cut >= 2
                            && out.at(cut - 1).isLowSurrogate()
                            && out.at(cut - 2).isHighSurrogate())
                           ? 2 : 1;
                break;
            }
        }
        out = out.left(cut);
        while (!out.isEmpty()
               && (out.back().isHighSurrogate()
                   || out.back() == QChar(0x200C)
                   || out.back() == QChar(0x200D)))
            out.chop(1);
        out = out.trimmed();
    }
    return out;
}
} // namespace

bool renamePlace(QVariantList& places, int index,
                 const QString& nickname) {
    if (index < 0 || index >= places.size()) return false;
    const QString clean = cleanNickname(nickname);
    QVariantMap place = places.at(index).toMap();
    const QString current =
        place.value(QStringLiteral("nickname")).toString();
    if (current == clean) return false;
    if (clean.isEmpty())
        place.remove(QStringLiteral("nickname"));
    else
        place[QStringLiteral("nickname")] = clean;
    places[index] = place;
    return true;
}

QString displayName(const QVariantMap& place) {
    // Clean on read too (batch1043): a stored invisible/dirty
    // nickname must fall back / show cleaned, not blank/spoof.
    const QString nick = cleanNickname(
        place.value(QStringLiteral("nickname")).toString());
    return nick.isEmpty()
        ? place.value(QStringLiteral("name")).toString() : nick;
}

bool applyPinOrder(QVariantList& places, int& selected) {
    // Stable partition by index so the selection can follow its
    // place to the new position.
    QVector<int> order;
    for (int i = 0; i < places.size(); ++i)
        if (isPinned(places.at(i).toMap())) order << i;
    for (int i = 0; i < places.size(); ++i)
        if (!isPinned(places.at(i).toMap())) order << i;
    bool changed = false;
    for (int i = 0; i < order.size(); ++i)
        if (order.at(i) != i) changed = true;
    if (!changed) return false;
    QVariantList next;
    int nextSelected = selected;
    for (int i = 0; i < order.size(); ++i) {
        next << places.at(order.at(i));
        if (order.at(i) == selected) nextSelected = i;
    }
    places = next;
    selected = nextSelected;
    return true;
}

bool setPinned(QVariantList& places, int& selected, int index,
               bool pinned) {
    if (index < 0 || index >= places.size()) return false;
    QVariantMap place = places.at(index).toMap();
    if (isPinned(place) == pinned) return false;
    if (pinned)
        place[QStringLiteral("pinned")] = true;
    else
        place.remove(QStringLiteral("pinned"));
    places[index] = place;
    applyPinOrder(places, selected);
    return true;
}

namespace {
// One stored scalar the app could have written, or nothing:
// strings capped, numbers finite, booleans only where the key is a
// real flag (strict JSON bool — "true"/1 never coerce). Nested
// objects never occur in a place snapshot and are dropped.
bool storedScalar(const QString& key, const QJsonValue& v, QVariant& out) {
    static const QStringList boolKeys{
        QStringLiteral("pinned"), QStringLiteral("hasData"),
        QStringLiteral("stale"), QStringLiteral("isCurrentLocation"),
        QStringLiteral("locationStale"), QStringLiteral("isDay"),
        QStringLiteral("official")};
    if (boolKeys.contains(key)) {
        if (!v.isBool()) return false; // "true"/1 never coerce
        out = v.toBool();
        return true;
    }
    if (v.isBool()) return false;
    if (v.isDouble()) {
        if (!std::isfinite(v.toDouble())) return false;
        out = v.toDouble();
        return true;
    }
    if (v.isString()) {
        out = v.toString().left(2000);
        return true;
    }
    return false;
}
// Snapshot lists (hourly/daily/alerts): object rows of scalars,
// capped well above what a fetch writes (24 h / 7 d / ~10 alerts).
QVariantList storedRows(const QJsonArray& arr, int cap) {
    QVariantList rows;
    for (const QJsonValue& v : arr) {
        if (rows.size() >= cap) break;
        if (!v.isObject()) continue;
        QVariantMap row;
        const QJsonObject o = v.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) {
            QVariant scalar;
            if (storedScalar(it.key(), it.value(), scalar))
                row[it.key()] = scalar;
        }
        if (!row.isEmpty()) rows << row;
    }
    return rows;
}
} // namespace

QVariantList normalizeStoredPlaces(const QJsonArray& stored,
                                   int& selected) {
    QVariantList places;
    int nextSelected = 0;
    bool haveCurrent = false;
    for (int i = 0; i < stored.size(); ++i) {
        if (places.size() >= kMaxStoredPlaces) break;
        if (!stored.at(i).isObject()) continue;
        const QJsonObject o = stored.at(i).toObject();
        const QJsonValue latV = o.value(QStringLiteral("lat"));
        const QJsonValue lonV = o.value(QStringLiteral("lon"));
        if (!latV.isDouble() || !lonV.isDouble()) continue;
        const double lat = latV.toDouble(), lon = lonV.toDouble();
        if (!std::isfinite(lat) || !std::isfinite(lon) || lat < -90.0
            || lat > 90.0 || lon < -180.0 || lon > 180.0)
            continue;
        const QJsonValue nameV = o.value(QStringLiteral("name"));
        if (!nameV.isString()) continue;
        const QString name = nameV.toString().trimmed().left(200);
        if (name.isEmpty()) continue;
        const bool current =
            o.value(QStringLiteral("isCurrentLocation")).toBool()
            && o.value(QStringLiteral("isCurrentLocation")).isBool();
        if (current && haveCurrent) continue; // shadowed second fix
        bool duplicate = false;
        if (!current) {
            for (const QVariant& v : places) {
                const QVariantMap p = v.toMap();
                if (p.value(QStringLiteral("isCurrentLocation")).toBool())
                    continue; // saved twin of the current place is real
                if (std::abs(p.value(QStringLiteral("lat")).toDouble()
                             - lat)
                        < 0.01
                    && std::abs(p.value(QStringLiteral("lon")).toDouble()
                                - lon)
                           < 0.01)
                    duplicate = true;
            }
        }
        if (duplicate) continue;
        QVariantMap place;
        for (auto it = o.begin(); it != o.end(); ++it) {
            const QString key = it.key();
            if (it.value().isArray()) {
                const int cap = key == QStringLiteral("hourly") ? 48
                    : key == QStringLiteral("daily")          ? 32
                    : key == QStringLiteral("alerts")         ? 20
                                                              : 64;
                QVariantList rows = storedRows(it.value().toArray(), cap);
                if (!rows.isEmpty()) place[key] = rows;
                continue;
            }
            QVariant scalar;
            if (storedScalar(key, it.value(), scalar)) place[key] = scalar;
        }
        place[QStringLiteral("name")] = name;
        place[QStringLiteral("lat")] = lat;
        place[QStringLiteral("lon")] = lon;
        const QJsonValue regionV = o.value(QStringLiteral("region"));
        place[QStringLiteral("region")] =
            regionV.isString() ? regionV.toString().left(200) : QString();
        // Write-path caps: renamePlace 40, setPlaceNote 200.
        const QString nick =
            o.value(QStringLiteral("nickname")).toString().trimmed();
        if (o.value(QStringLiteral("nickname")).isString()
            && !nick.isEmpty())
            place[QStringLiteral("nickname")] = nick.left(40);
        else
            place.remove(QStringLiteral("nickname"));
        const QString note =
            o.value(QStringLiteral("note")).toString().trimmed();
        if (o.value(QStringLiteral("note")).isString() && !note.isEmpty())
            place[QStringLiteral("note")] = note.left(200);
        else
            place.remove(QStringLiteral("note"));
        if (!place.value(QStringLiteral("pinned")).toBool())
            place.remove(QStringLiteral("pinned"));
        if (current) {
            place[QStringLiteral("isCurrentLocation")] = true;
            // A restored fix is last-known until re-located.
            place[QStringLiteral("locationStale")] = true;
            haveCurrent = true;
            const QString src =
                o.value(QStringLiteral("locationSource")).toString();
            if (src != QStringLiteral("system")
                && src != QStringLiteral("ip"))
                place.remove(QStringLiteral("locationSource"));
            const QJsonValue acc =
                o.value(QStringLiteral("locationAccuracy"));
            if (!acc.isDouble() || acc.toDouble() < 0)
                place.remove(QStringLiteral("locationAccuracy"));
        } else {
            place.remove(QStringLiteral("isCurrentLocation"));
            place.remove(QStringLiteral("locationStale"));
        }
        // A snapshot claim needs a real temperature behind it; a
        // restored snapshot is stale until a refresh lands.
        const bool hasData =
            place.value(QStringLiteral("hasData")).toBool()
            && o.value(QStringLiteral("temp")).isDouble()
            && std::isfinite(o.value(QStringLiteral("temp")).toDouble());
        place[QStringLiteral("hasData")] = hasData;
        place[QStringLiteral("stale")] = hasData;
        const QJsonValue fetched =
            o.value(QStringLiteral("fetchedAt"));
        if (!fetched.isDouble() || fetched.toDouble() < 0)
            place.remove(QStringLiteral("fetchedAt"));
        if (i == selected) nextSelected = int(places.size());
        places << place;
    }
    selected = places.isEmpty()
        ? 0
        : std::clamp(nextSelected, 0, int(places.size()) - 1);
    return places;
}

QHash<QString, qint64> normalizeNotifiedAlerts(const QJsonObject& stored,
                                               qint64 nowSecs) {
    const qint64 cutoff = nowSecs - 14 * 24 * 3600;
    QVector<QPair<qint64, QString>> kept;
    for (auto it = stored.begin(); it != stored.end(); ++it) {
        if (it.key().isEmpty() || it.key().size() > 200) continue;
        if (!it.value().isDouble()) continue;
        const double ts = it.value().toDouble();
        if (!std::isfinite(ts) || ts != std::floor(ts)) continue;
        const qint64 secs = qint64(ts);
        if (secs < cutoff || secs > nowSecs + 24 * 3600) continue;
        kept << qMakePair(secs, it.key());
    }
    std::sort(kept.begin(), kept.end(),
              [](const auto& a, const auto& b) { return a.first > b.first; });
    QHash<QString, qint64> out;
    for (const auto& kv : kept) {
        if (out.size() >= 500) break;
        out[kv.second] = kv.first;
    }
    return out;
}

} // namespace weatherplaces
