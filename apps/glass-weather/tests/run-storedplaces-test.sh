#!/bin/sh
# Build + run the stored-places harness (backend batch348): real
# WeatherBackend load() over a seeded places.json in a temp XDG
# data dir. Needs Qt6 Core/Gui/Qml/Network/DBus dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc-qt6 || command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$app/src" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/../../common" -Wall -Wextra -I"$app/src" \
    "$here/storedplaces-test.cpp" "$work/moc_backend.cpp" \
    "$app/src/backend.cpp" "$app/src/placeorder.cpp" \
    "$app/src/summary.cpp" "$app/src/maptiles.cpp" \
    "$app/src/units.cpp" "$app/src/derived.cpp" \
    "$app/src/astro.cpp" "$app/src/location.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Network Qt6DBus) \
    -o "$work/storedplaces-test"
mkdir -p "$work/home" "$work/data" "$work/config" "$work/cache"
HOME="$work/home" XDG_DATA_HOME="$work/data" \
    XDG_CONFIG_HOME="$work/config" XDG_CACHE_HOME="$work/cache" \
    QT_QPA_PLATFORM=offscreen "$work/storedplaces-test"
