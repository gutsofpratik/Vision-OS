#include "selection.h"
#include <QSet>
#include <algorithm>

namespace GlassSelection {

QStringList dedupe(const QStringList& paths) {
    QStringList out;
    QSet<QString> seen;
    for (const QString& p : paths) {
        if (p.isEmpty() || seen.contains(p)) continue;
        seen.insert(p);
        out.append(p);
    }
    return out;
}

QStringList toggle(const QStringList& selection, const QString& path) {
    QStringList out = dedupe(selection);
    if (path.isEmpty()) return out;
    if (out.contains(path)) out.removeAll(path);
    else out.append(path);
    return out;
}

QStringList range(const QStringList& visibleOrder,
                  const QString& anchor, const QString& target) {
    const QStringList visible = dedupe(visibleOrder);
    const int to = visible.indexOf(target);
    if (to < 0) return {};
    const int from = visible.indexOf(anchor);
    if (from < 0) return {target};
    const int lo = std::min(from, to);
    const int hi = std::max(from, to);
    return visible.mid(lo, hi - lo + 1);
}

QStringList unite(const QStringList& selection,
                  const QStringList& extra) {
    QStringList out = dedupe(selection);
    for (const QString& p : dedupe(extra))
        if (!out.contains(p)) out.append(p);
    return out;
}

QStringList prune(const QStringList& selection,
                  const QStringList& allowed) {
    const QSet<QString> keep(allowed.begin(), allowed.end());
    QStringList out;
    for (const QString& p : dedupe(selection))
        if (keep.contains(p)) out.append(p);
    return out;
}

FavouriteResult setFavourites(const QStringList& favourites,
                              const QStringList& paths, bool favourite) {
    FavouriteResult result;
    result.favourites = dedupe(favourites);
    for (const QString& p : dedupe(paths)) {
        const bool is = result.favourites.contains(p);
        if (is == favourite) {
            ++result.unchanged;
        } else if (favourite) {
            result.favourites.append(p);
            ++result.changed;
        } else {
            result.favourites.removeAll(p);
            ++result.changed;
        }
    }
    return result;
}

bool allFavourites(const QStringList& favourites,
                   const QStringList& paths) {
    const QStringList wanted = dedupe(paths);
    if (wanted.isEmpty()) return false;
    const QSet<QString> favs(favourites.begin(), favourites.end());
    for (const QString& p : wanted)
        if (!favs.contains(p)) return false;
    return true;
}

} // namespace GlassSelection
