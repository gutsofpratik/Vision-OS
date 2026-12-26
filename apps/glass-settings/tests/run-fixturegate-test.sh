#!/bin/sh
# Build + run the Settings fixture-gate harness (batch526).
# Header-only gate: Qt6 Core dev files (pkg-config) suffice.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/fixturegate-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/fixturegate-test"
"$work/fixturegate-test"
