#!/bin/sh
# Build + run the Prefs stored-value load harness. Needs Qt6 dev.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || command -v moc-qt6 || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/glasspreferences.h" -o "$work/moc_glasspreferences.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/prefs-load-test.cpp" "$app/src/glasspreferences.cpp" \
    "$work/moc_glasspreferences.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/prefs-load-test"
QT_QPA_PLATFORM=offscreen "$work/prefs-load-test"
