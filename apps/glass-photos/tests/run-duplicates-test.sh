#!/bin/sh
# Build + run the exact-duplicates harness (size-first grouping,
# SHA-256 proof, merge-time re-check, keeper choice, cancel).
# Needs Qt6 Core dev files. TMPDIR is honoured so callers on a
# full /tmp can point the build elsewhere.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/duplicates-test.cpp" "$app/src/duplicates.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/duplicates-test"
"$work/duplicates-test"
