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
    // Batch528: membership through a set, not QStringList::contains
    // per path -- a library-scale selection (Cmd+A, then
    // Cmd+Shift-click a range) made this quadratic and froze
    // Photos for seconds on the GUI thread. Order unchanged:
    // existing selection first, then new range members.
    QStringList out = dedupe(selection);
    QSet<QString> seen(out.begin(), out.end());
    for (const QString& p : dedupe(extra)) {
        if (seen.contains(p)) continue;
        seen.insert(p);
        out.append(p);
    }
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
    // Batch528: same quadratic trap as unite() -- contains() /
    // removeAll() per path over a library-scale favourites list
    // and selection. Membership and removal go through sets and
    // one filter pass; list order and changed/unchanged counts
    // are exactly as before.
    FavouriteResult result;
    result.favourites = dedupe(favourites);
    const QSet<QString> current(result.favourites.begin(),
                                result.favourites.end());
    const QStringList wanted = dedupe(paths);
    if (favourite) {
        for (const QString& p : wanted) {
            if (current.contains(p)) {
                ++result.unchanged;
            } else {
                result.favourites.append(p);
                ++result.changed;
            }
        }
    } else {
        QSet<QString> removing;
        for (const QString& p : wanted) {
            if (current.contains(p)) {
                removing.insert(p);
                ++result.changed;
            } else {
                ++result.unchanged;
            }
        }
        if (!removing.isEmpty()) {
            QStringList kept;
            kept.reserve(result.favourites.size() - removing.size());
            for (const QString& p : result.favourites)
                if (!removing.contains(p)) kept.append(p);
            result.favourites = kept;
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
