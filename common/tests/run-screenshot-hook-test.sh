#!/bin/sh
# Security batch481 harness (NOT VM): GLASS_SCREENSHOT dev hook.
# Needs Qt6 Core/Gui/Qml/Quick dev files.
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
common=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$common" \
    "$here/screenshot-hook-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
    -o "$work/screenshot-hook-test" || exit 1
pass=0; fail=0
ok() { if [ "$1" = 0 ]; then pass=$((pass+1)); echo "PASS $2";
       else fail=$((fail+1)); echo "FAIL $2"; fi; }
run() { # platform outpath
    GLASS_SCREENSHOT="$2" QT_QPA_PLATFORM="$1" QSG_RHI_BACKEND=software \
        timeout 10 "$work/screenshot-hook-test" >/dev/null 2>&1
    echo $?
}
# 1. Real platform + leaked env: inert (watchdog 42), nothing written.
rc=$(run minimal "$work/prod.png")
[ "$rc" = 42 ] && [ ! -e "$work/prod.png" ]; ok $? "non-offscreen inert rc=$rc"
# 2. Real platform + symlink to victim: inert, victim byte-exact.
printf 'victim\n' > "$work/victim.txt"
ln -s "$work/victim.txt" "$work/prod-link.png"
rc=$(run minimal "$work/prod-link.png")
[ "$rc" = 42 ] && [ "$(cat "$work/victim.txt")" = victim ]
ok $? "non-offscreen symlink untouched rc=$rc"
# 3. Offscreen QA (scripts/screenshots.sh): still saves, exits 0.
rc=$(run offscreen "$work/qa.png")
[ "$rc" = 0 ] && [ -s "$work/qa.png" ]; ok $? "offscreen saves rc=$rc"
# 4. Offscreen + planted symlink: refused, victim byte-exact.
printf 'victim\n' > "$work/victim2.txt"
ln -s "$work/victim2.txt" "$work/qa-link.png"
rc=$(run offscreen "$work/qa-link.png")
[ "$rc" != 0 ] && [ "$(cat "$work/victim2.txt")" = victim ]
ok $? "offscreen symlink refused rc=$rc"
# 5. No env var: inert on offscreen too.
QT_QPA_PLATFORM=offscreen QSG_RHI_BACKEND=software \
    timeout 10 "$work/screenshot-hook-test" >/dev/null 2>&1; rc=$?
[ "$rc" = 42 ]; ok $? "no env inert rc=$rc"
echo "$pass PASS / $fail FAIL"
[ "$fail" = 0 ]
