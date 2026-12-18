#!/bin/sh
# Build + run the lyrics parser harness (LRC, ID3 USLT/SYLT, FLAC
# Vorbis, MP4 ©lyr, sidecar precedence, corrupt fixtures).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/lyrics-test.cpp" "$app/src/lyrics.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/lyrics-test"
"$work/lyrics-test"
