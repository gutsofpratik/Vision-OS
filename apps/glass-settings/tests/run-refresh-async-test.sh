#!/bin/sh
# Build + run the async-refresh backend harness. Needs Qt6
# Core/Gui/Qml/Quick dev files (pkg-config) and moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/personalinputbackend.h" \
    -o "$work/moc_personalinputbackend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
    "$here/refresh-async-test.cpp" \
    "$app/src/personalinputbackend.cpp" \
    "$work/moc_personalinputbackend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
    -o "$work/refresh-async-test"
mkdir -p "$work/home"
GLASS_SETTINGS_TEST_HARNESS=1 HOME="$work/home" \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    QT_QPA_PLATFORM=offscreen "$work/refresh-async-test"
