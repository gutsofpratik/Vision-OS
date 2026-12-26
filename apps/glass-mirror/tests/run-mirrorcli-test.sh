#!/bin/sh
# Security batch331 Mirror child-process trust harness:
# fixture/config hooks gated, child env scrubbed.
# Needs Qt6 Core/DBus/Qml dev + moc. Harness is NOT VM.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/config" "$work/runtime"
chmod 700 "$work/runtime"
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -O0 -std=c++20 -fPIC -I"$app/src" "$here/mirrorcli-test.cpp" \
    "$app/src/backend.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus Qt6Qml) \
    -o "$work/mirrorcli-test"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
XDG_RUNTIME_DIR="$work/runtime" \
DBUS_SESSION_BUS_ADDRESS="unix:path=$work/runtime/bus" \
    "$work/mirrorcli-test"
