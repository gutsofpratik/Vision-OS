#!/bin/sh
# Build + run the saveTranscript planted-link harness
# (security batch316). Needs Qt6 Core/Gui/Qml dev files
# (pkg-config) + moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/termlink-test.cpp" "$app/src/backend.cpp" \
    "$app/src/vtgrid.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -lz -o "$work/termlink-test"
mkdir -p "$work/home/Documents" "$work/config"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
    QT_QPA_PLATFORM=offscreen "$work/termlink-test"
