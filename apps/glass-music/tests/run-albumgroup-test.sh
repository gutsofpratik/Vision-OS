#!/bin/sh
# Build + run the album-grouping harness. Needs Qt6 Core dev.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/albumgroup-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/albumgroup-test"
"$work/albumgroup-test"
