#!/bin/sh
# Build + run the poster-frame rules harness (src/poster.h):
# cache identity, seek target, thumbnail size, failure-retry
# cadence, prune guard. Pure QtCore -- the decode itself needs
# QtMultimedia and a real recorded file.
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/poster-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/poster-test"
"$work/poster-test"
