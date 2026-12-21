#!/bin/sh
# Build + run the trusted-player harness (security batch53):
# paplay/pw-play/ffplay/aplay never PATH-resolved, home shadow and
# /tmp symlink to it refused, temp fake only under
# GLASS_CLOCK_TEST_HARNESS=1, child env scrubbed. Needs Qt6 Core.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d /tmp/glass-clock-trusted-build.XXXXXX)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/trusted-player-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/trusted-player-test"
"$work/trusted-player-test"
