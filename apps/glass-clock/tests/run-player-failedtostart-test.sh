#!/bin/sh
# Build + run the player FailedToStart harness (timer ring, timer
# preview and alarm preview against an unstartable fake paplay).
# Needs Qt6 Core/DBus/Qml dev files and moc; honours TMPDIR for
# the build dir. Runs against a throwaway HOME.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/player-failedtostart-test.cpp" "$app/src/backend.cpp" \
    "$app/src/timerrecents.cpp" "$app/src/stopwatchstate.cpp" \
    "$app/src/timerstate.cpp" "$app/src/menubarstate.cpp" \
    "$app/src/worldclock.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus Qt6Qml) \
    -o "$work/player-failedtostart-test"
mkdir -p "$work/home"
# Fake paplay is a temp-dir player: trusted only under the
# explicit harness opt-in (batch53), TMPDIR pinned to /tmp so
# the canonical fake path is a temp path.
mkdir -p "$work/sounds"
cp "$app"/sounds/*.wav "$work/sounds/"
TMPDIR=/tmp HOME="$work/home" GLASS_CLOCK_TEST_HARNESS=1 \
    "$work/player-failedtostart-test" "$work/sounds"
