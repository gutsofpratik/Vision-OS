#!/bin/sh
# Build + run the adaptive share-sheet harness. Needs Qt6 dev.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || command -v moc-qt6 || echo /usr/lib/qt6/moc)
"$moc" "$app/src/glassshare.h" -o "$work/moc_glassshare.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/share-targets-test.cpp" "$app/src/glassshare.cpp" \
    "$work/moc_glassshare.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/share-targets-test"
QT_QPA_PLATFORM=offscreen "$work/share-targets-test"
python3 "$here/share-guard-test.py"
