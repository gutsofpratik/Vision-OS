#!/bin/sh
# Build + run the proc-input path harness (security batch501):
# GLASS_SETTINGS_PROC_INPUT honoured only under
# GLASS_SETTINGS_TEST_HARNESS=1 for a canonical temp regular
# file, else the real /proc/bus/input/devices -- a leaked
# session env can no longer hang Settings / the trackpad
# guard on a FIFO, stream an unbounded device, or spoof
# devices into kcminputrc. Needs Qt6 Core.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d /tmp/glass-settings-procinput-build.XXXXXX)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/procinput-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/procinput-test"
timeout 30 "$work/procinput-test"
