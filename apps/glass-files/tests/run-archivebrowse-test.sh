#!/bin/sh
# Build + run the archive-browsing harness (zip directory parse,
# tar listing, capped single-entry extraction, unsafe entries).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/archivebrowse-test.cpp" "$app/src/archivebrowse.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/archivebrowse-test"
"$work/archivebrowse-test"
