#!/bin/sh
# Build + run the saved-search criteria harness (validation, kind
# categories, matching, summary, JSON persistence).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/savedsearch-test.cpp" "$app/src/savedsearch.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/savedsearch-test"
"$work/savedsearch-test"
