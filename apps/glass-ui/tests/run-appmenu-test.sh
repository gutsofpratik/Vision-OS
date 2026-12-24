#!/bin/sh
# Build + run the GlassAppMenu publish harness. Needs Qt6 dev
# and dbus-run-session/dbus-monitor for the private bus.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || command -v moc-qt6 || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/glassappmenu.h" -o "$work/moc_glassappmenu.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/appmenu-publish-test.cpp" "$app/src/glassappmenu.cpp" \
    "$work/moc_glassappmenu.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus Qt6Qml) \
    -o "$work/appmenu-publish-test"
dbus-run-session -- "$work/appmenu-publish-test"
