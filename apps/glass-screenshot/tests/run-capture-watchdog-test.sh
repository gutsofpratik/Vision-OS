#!/bin/sh
# Build + run the capture-watchdog harness (a hung spectacle
# must not wedge a bounded full/window capture forever;
# region capture is never watchdog-killed). Needs Qt6
# Gui/Qml dev files (pkg-config) and moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
    "$here/capture-watchdog-test.cpp" "$app/src/backend.cpp" \
    "$app/src/captureoptions.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/capture-watchdog-test"
QT_QPA_PLATFORM=offscreen "$work/capture-watchdog-test"
