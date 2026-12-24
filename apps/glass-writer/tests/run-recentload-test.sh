#!/bin/sh
# Build + run the Writer recent.json load-bound harness
# (security batch391). Needs Qt6 Core/Qml dev files (pkg-config)
# and moc. Each phase gets a throwaway HOME and a timeout, so a
# FIFO//dev/zero hang fails that phase instead of the whole run.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/recentload-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml) \
    -o "$work/recentload-test"
fail=0
for phase in normal drifted oversize fifo zero missing; do
    mkdir -p "$work/home-$phase"
    if HOME="$work/home-$phase" \
       XDG_DATA_HOME="$work/home-$phase/.local/share" \
       QT_QPA_PLATFORM=offscreen \
       timeout 10 "$work/recentload-test" "$phase"; then
        echo "phase $phase ok"
    else
        echo "phase $phase FAILED rc=$?"
        fail=1
    fi
done
[ "$fail" -eq 0 ] && echo "ALL PASS"
exit "$fail"
