#pragma once
#include <QStringList>

// Pure multi-selection logic for the Photos grid (macOS grammar:
// plain click replaces, Cmd/Ctrl-click toggles, Shift-click takes
// the range from the anchor, Cmd+Shift-click adds that range,
// Cmd+A takes everything visible). Kept dependency-free (QtCore
// only) so tests/selection-test.cpp can exercise every rule
// without a GUI, and the QML grid calls these through the backend
// instead of re-implementing them in JavaScript — one definition
// of what a click means.
namespace GlassSelection {

// Drop empties and duplicates, keeping first-seen order. Every
// entry point below normalises its inputs through this, so a
// hand-built or stale list can never select a photo twice.
QStringList dedupe(const QStringList& paths);

// Cmd/Ctrl-click: remove `path` if selected, else append it.
QStringList toggle(const QStringList& selection, const QString& path);

// Shift-click: the inclusive slice of `visibleOrder` between
// `anchor` and `target`, in visible order whichever direction
// the user clicked. A missing anchor (first click, or the anchor
// left the view) degrades to just the target; a target that is
// not visible selects nothing rather than guessing.
QStringList range(const QStringList& visibleOrder,
                  const QString& anchor, const QString& target);

// Cmd+Shift-click: union, existing selection first, then any
// range members not already in it (visible order preserved).
QStringList unite(const QStringList& selection,
                  const QStringList& extra);

// Keep only paths still in `allowed` (the visible set after a
// search/album change, or the survivors of a batch trash).
QStringList prune(const QStringList& selection,
                  const QStringList& allowed);

// Batch favourite bookkeeping over the persisted favourites list:
// set every path in `paths` to `favourite`, counting only real
// changes. Returns the new list; `changed`/`unchanged` split the
// (deduped) input so the UI can report honestly instead of
// claiming N changes when half were already favourites.
struct FavouriteResult {
    QStringList favourites;
    int changed = 0;
    int unchanged = 0;
};
FavouriteResult setFavourites(const QStringList& favourites,
                              const QStringList& paths, bool favourite);

// True when every (deduped, non-empty) path is a favourite —
// drives "Favourite" vs "Unfavourite" for a multi-selection.
// An empty selection is not "all favourite".
bool allFavourites(const QStringList& favourites,
                   const QStringList& paths);

} // namespace GlassSelection
