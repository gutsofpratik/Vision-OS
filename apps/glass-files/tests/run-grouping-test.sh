#!/bin/sh
# Build + run the group-by bucket harness (key normalisation,
# name/kind/date/size labels, ordering ranks).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/grouping-test.cpp" "$app/src/grouping.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/grouping-test"
"$work/grouping-test"
