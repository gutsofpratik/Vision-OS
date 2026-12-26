#!/bin/sh
# Build + run the summary block-tag harness (backend batch924).
# Needs Qt6 Core dev files (pkg-config).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/summaryblock-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/summaryblock-test"
"$work/summaryblock-test"
