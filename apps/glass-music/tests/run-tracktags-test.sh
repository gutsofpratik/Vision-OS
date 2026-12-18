#!/bin/sh
# Build + run the genre/composer tag parser harness (ID3v2.2/2.3/2.4,
# ID3v1 fallback, FLAC Vorbis, MP4 ©gen/gnre/©wrt, corrupt fixtures).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/tracktags-test.cpp" "$app/src/tracktags.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/tracktags-test"
"$work/tracktags-test"
