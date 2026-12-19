#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Saved-place ordering, kept pure (no QObject/network) so the harness
// in tests/ can exercise it directly, like glass-monitor's columns
// core. The backend owns persistence; this only rearranges the list
// and keeps the selection pointing at the same place.
namespace weatherplaces {

// True when moving the place at `index` by `delta` stays in bounds
// (and actually moves it). Used to enable/disable the move controls.
bool canMove(int count, int index, int delta);

// Move the place at `from` to position `to`, shifting the places in
// between by one. `selected` is adjusted so it keeps pointing at the
// same place it pointed at before the move. Returns false and leaves
// both arguments untouched for an out-of-range or no-op move.
bool movePlace(QVariantList& places, int& selected, int from, int to);

// Place nickname ("Home", "Office"): stored beside the geocoded
// name, never replacing it, so forecasts/alerts keyed by
// coordinates and the original name survive a rename. Empty
// nickname clears it. Trimmed, capped at 40 characters. Returns
// false for an out-of-range index or an unchanged nickname.
bool renamePlace(QVariantList& places, int index,
                 const QString& nickname);

// What the UI shows: nickname when set, else the geocoded name.
QString displayName(const QVariantMap& place);

// Pinned places ("Home" first): a pinned flag stored beside the
// name; pinned places float to the top of the sidebar in their
// existing relative order (stable), unpinned keep theirs below.
// Pinning/unpinning re-applies that order and the selection keeps
// pointing at the same place. Unpinning does not send a place to
// the bottom — it stays where it is among the unpinned. Returns
// false for an out-of-range index or an unchanged pin state.
bool isPinned(const QVariantMap& place);
bool setPinned(QVariantList& places, int& selected, int index,
               bool pinned);
// Re-apply pinned-first order (e.g. after a hand-edited store);
// selection follows its place. Returns true when order changed.
bool applyPinOrder(QVariantList& places, int& selected);

} // namespace weatherplaces
