#!/bin/sh
# Security batch451: deleted-photos/photo-locations store intake
# harness (real PhotosBackend + parse logic). Needs Qt6 dev.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
[ -x "$moc" ] || moc=$(command -v moc)
"$moc" -I"$app/src" $(pkg-config --cflags Qt6Core Qt6Gui Qt6Qml) \
    "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
    "$here/photostore-test.cpp" "$app/src/backend.cpp" \
    "$app/src/autolibrary.cpp" "$app/src/livetext.cpp" \
    "$app/src/exif.cpp" "$app/src/selection.cpp" \
    "$app/src/duplicates.cpp" "$app/src/places.cpp" \
    "$app/src/people.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Network) \
    -o "$work/photostore-test"
mkdir -p "$work/config" "$work/tmp" "$work/home"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
    XDG_DATA_HOME="$work/home/.local/share" TMPDIR="$work/tmp" \
    QT_QPA_PLATFORM=offscreen timeout 30 "$work/photostore-test"
