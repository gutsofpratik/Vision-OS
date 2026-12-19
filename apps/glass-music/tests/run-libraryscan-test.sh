#!/bin/sh
# Build + run the library-scan harness: off-thread scan core
# (tagged identity/fallback preservation, favourite snapshot,
# sorting, cap, tag cache hit/prune, cooperative cancel, progress
# counts, worker-thread run).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/libraryscan-test.cpp" "$app/src/libraryscan.cpp" \
    "$app/src/tracktags.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/libraryscan-test"
"$work/libraryscan-test"
