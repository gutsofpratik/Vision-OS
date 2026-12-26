#!/bin/sh
# Build + run the volume-merge harness (pure QtCore header).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/volumemerge-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/volumemerge-test"
"$work/volumemerge-test"
