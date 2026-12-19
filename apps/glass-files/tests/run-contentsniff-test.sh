#!/bin/sh
# Build + run the content-identification harness. Needs Qt6
# Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/contentsniff-test.cpp" "$app/src/contentsniff.cpp" \
    "$app/src/filekind.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/contentsniff-test"
"$work/contentsniff-test"
