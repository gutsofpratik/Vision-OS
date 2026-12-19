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

} // namespace weatherplaces
