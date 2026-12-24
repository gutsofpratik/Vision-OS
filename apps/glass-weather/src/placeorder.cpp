#include "placeorder.h"
#include <algorithm>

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

bool renamePlace(QVariantList& places, int index,
                 const QString& nickname) {
    if (index < 0 || index >= places.size()) return false;
    const QString clean = nickname.trimmed().left(40);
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
    const QString nick =
        place.value(QStringLiteral("nickname")).toString().trimmed();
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

} // namespace weatherplaces
