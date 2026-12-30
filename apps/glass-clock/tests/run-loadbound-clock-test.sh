#!/bin/sh
# Build + run the batch396 bounded Clock store load harness.
# Needs Qt6 Core/Qml/DBus dev files. Honours TMPDIR for the build
# dir; each phase gets a fresh throwaway data dir and a timeout
# so a hang (planted FIFO / /dev/zero) fails instead of wedging.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
[ -x "$moc" ] || moc=moc
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/loadbound-clock-test.cpp" "$app/src/backend.cpp" \
    "$app/src/timerrecents.cpp" "$app/src/stopwatchstate.cpp" \
    "$app/src/timerstate.cpp" "$app/src/menubarstate.cpp" \
    "$app/src/worldclock.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml Qt6DBus) \
    -o "$work/loadbound-clock-test"
fail=0
for phase in normal drifted oversize corrupt fifo zero missing; do
    echo "phase $phase"
    GLASS_CLOCK_TEST_HARNESS=1 GLASS_CLOCK_MENUBAR_OFF=1 GLASS_CLOCK_DATA_DIR="$work/data-$phase" \
        timeout 10 "$work/loadbound-clock-test" "$phase" \
        || { echo "FAIL phase $phase rc=$?"; fail=1; }
done
[ "$fail" -eq 0 ] && echo "ALL PASS"
exit "$fail"
