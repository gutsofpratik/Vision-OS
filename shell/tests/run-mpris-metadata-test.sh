#!/bin/sh
# Security batch441: player-controlled MPRIS metadata/artUrl intake.
# Needs Qt6 Core/DBus/Qml dev files + moc. No session bus needed:
# props are fed to the real controller as GetAll delivers them.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$shell/src" "$shell/src/mpris.h" -o "$work/moc_mpris.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$shell/src" \
    "$here/mpris-metadata-test.cpp" "$shell/src/mpris.cpp" \
    "$work/moc_mpris.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus Qt6Qml) \
    -o "$work/mpris-metadata-test"
QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=disabled: \
    "$work/mpris-metadata-test"
