#pragma once
#include <QVariantList>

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

} // namespace weatherplaces
