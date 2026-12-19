#!/bin/sh
# Build + run the trim/export rules harness (src/trim.h):
# range validation, in/out clamping, ffmpeg argument lists,
# progress parsing, naming. When ffmpeg is installed the
# harness also exports a real generated clip in both modes
# with those exact arguments (SKIP printed when absent).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/trim-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/trim-test"
"$work/trim-test"
