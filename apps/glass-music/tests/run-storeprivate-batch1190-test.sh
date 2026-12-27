#!/bin/sh
# Build + run the batch1190 Music store-private harness against
# the real MusicBackend. Needs Qt6 Core/Gui/Qml/Multimedia/DBus
# dev files (pkg-config) and moc. Temp HOME/XDG: no user data is
# touched. timeout bounds the pre-fix FIFO constructor hang.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
root=$(CDPATH= cd -- "$app/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
"$moc" -I"$app/src" -I"$root/common" "$app/src/backend.h" \
    -o "$work/moc_backend.cpp"
"$moc" -I"$app/src" -I"$root/common" "$app/src/mpris.h" \
    -o "$work/moc_mpris.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$app/src" -I"$root/common" \
    "$here/storeprivate-batch1190-test.cpp" \
    "$app/src/backend.cpp" "$app/src/libraryscan.cpp" \
    "$app/src/lyrics.cpp" "$app/src/mpris.cpp" \
    "$app/src/tracktags.cpp" "$app/src/tageditor.cpp" \
    "$app/src/batchtags.cpp" \
    "$work/moc_backend.cpp" "$work/moc_mpris.cpp" \
    $(pkg-config --cflags --libs \
        Qt6Core Qt6Gui Qt6Qml Qt6Multimedia Qt6DBus) \
    -o "$work/storeprivate-batch1190-test"
mkdir -p "$work/home" "$work/config" "$work/data" "$work/cache" \
    "$work/runtime" "$work/home/Music"
chmod 700 "$work/runtime"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
XDG_DATA_HOME="$work/data" XDG_CACHE_HOME="$work/cache" \
XDG_RUNTIME_DIR="$work/runtime" QT_QPA_PLATFORM=offscreen \
DBUS_SESSION_BUS_ADDRESS="unix:path=$work/no-bus" \
    timeout 30 "$work/storeprivate-batch1190-test"
