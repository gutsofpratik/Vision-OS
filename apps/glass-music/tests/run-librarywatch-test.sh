#!/bin/sh
# Build + run the library-watch harness: filesystem auto-rescan
# rules (extension agreement, watch-set cap, debounce clock).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/librarywatch-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/librarywatch-test"
"$work/librarywatch-test"
