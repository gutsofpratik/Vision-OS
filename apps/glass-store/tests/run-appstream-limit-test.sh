#!/bin/sh
# Build + run the AppStream catalog read-bounds harness
# (security batch346: FIFO / device catalogs must not hang or
# OOM the Store; a normal metainfo file still loads).
# Needs Qt6 Core dev files. TMPDIR is honoured so callers on a
# full /tmp can point the build elsewhere.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/appstream-limit-test.cpp" "$app/src/appstream.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/appstream-limit-test"
"$work/appstream-limit-test"
