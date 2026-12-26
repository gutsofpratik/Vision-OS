#!/bin/sh
# Build + run the Store QA env-hook gate harness (security
# batch491). Needs Qt6 Core/Gui dev files (pkg-config).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/storeqa-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/storeqa-test"
export GLASS_STORE_VAR_ROOT=/tmp/fake-var
export GLASS_AUTO_UPDATE_STATUS=/tmp/fake-status
export GLASS_STORE_OFFLINE=1
export GLASS_STORE_METERED=1
export GLASS_STORE_PAGE=updates
fail=0
echo "--- inert (minimal platform, no harness: leaked env ignored)"
QT_QPA_PLATFORM=minimal "$work/storeqa-test" inert || fail=1
echo "--- inert (harness opt-in not exactly 1)"
GLASS_STORE_TEST_HARNESS=yes QT_QPA_PLATFORM=minimal \
    "$work/storeqa-test" inert || fail=1
echo "--- harness (GLASS_STORE_TEST_HARNESS=1)"
GLASS_STORE_TEST_HARNESS=1 QT_QPA_PLATFORM=minimal \
    "$work/storeqa-test" harness || fail=1
echo "--- offscreen (screenshot QA)"
QT_QPA_PLATFORM=offscreen "$work/storeqa-test" offscreen || fail=1
[ "$fail" -eq 0 ] && echo "storeqa: ALL PASS" \
    || { echo "storeqa: FAILURES"; exit 1; }
