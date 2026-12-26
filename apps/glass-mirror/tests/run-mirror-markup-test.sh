#!/bin/sh
# Security batch711: KDE Connect device names (unpaired LAN
# peer text) and the status/error banner must render
# PlainText (markup/img must not fetch). Needs Qt6
# Gui/Qml/Quick/Network dev files. No session bus needed;
# the probe server is loopback-only, started by the test.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(dirname -- "$(dirname -- "$(dirname -- "$here")")")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    "$here/mirror-markup-test.cpp" \
    $(pkg-config --cflags --libs Qt6Gui Qt6Qml Qt6Quick Qt6Network) \
    -o "$work/mirror-markup-test"
QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=disabled: \
    "$work/mirror-markup-test" "$root"
