#include "placeorder.h"

namespace weatherplaces {

bool canMove(int count, int index, int delta) {
    if (delta == 0 || index < 0 || index >= count) return false;
    const int to = index + delta;
    return to >= 0 && to < count;
}

bool movePlace(QVariantList& places, int& selected, int from, int to) {
    const int count = int(places.size());
    if (from < 0 || from >= count || to < 0 || to >= count || from == to)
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

} // namespace weatherplaces
