#!/bin/sh
# Build + run the Sleep Schedule harness (schedule math, managed
# Wake Up alarm sync, persistence, reconciliation). Needs Qt6
# Core/Qml/DBus dev files. Honours TMPDIR for the build dir and
# points the backend at a throwaway data dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(TMPDIR=/tmp mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
[ -x "$moc" ] || moc=moc
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/sleep-schedule-test.cpp" "$app/src/backend.cpp" \
    "$app/src/timerrecents.cpp" "$app/src/stopwatchstate.cpp" \
    "$app/src/timerstate.cpp" "$app/src/menubarstate.cpp" \
    "$app/src/worldclock.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml Qt6DBus) \
    -o "$work/sleep-schedule-test"
GLASS_CLOCK_MENUBAR_OFF=1 GLASS_CLOCK_TEST_HARNESS=1 GLASS_CLOCK_DATA_DIR="$work/data" "$work/sleep-schedule-test"
