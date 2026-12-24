#!/bin/sh
# Build + run the playlist-resolution harness: linear path->track
# resolution with exact order/duplicate semantics at library cap.
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/playlisttracks-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/playlisttracks-test"
"$work/playlisttracks-test"
