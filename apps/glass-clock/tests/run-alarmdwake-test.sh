#!/bin/sh
# Build + run the alarmd wakealarm-path harness (security
# batch496): GLASS_ALARMD_WAKEALARM honoured only under
# GLASS_CLOCK_TEST_HARNESS=1 for a canonical temp regular
# file, else the real /sys RTC node -- a leaked session env
# can no longer steer the daemon's truncating wakealarm
# write at an arbitrary user file. Needs Qt6 Core.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d /tmp/glass-clock-alarmdwake-build.XXXXXX)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/alarmdwake-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/alarmdwake-test"
"$work/alarmdwake-test"
