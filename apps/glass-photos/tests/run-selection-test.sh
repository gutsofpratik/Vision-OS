#!/bin/sh
# Build + run the multi-selection harness (toggle/range/union/
# prune + batch-favourite bookkeeping). Needs Qt6 Core dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/selection-test.cpp" "$app/src/selection.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/selection-test"
"$work/selection-test"
