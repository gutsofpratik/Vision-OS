#!/bin/sh
# Build + run the EXIF parser harness (crafted JPEG/PNG/WebP fixtures,
# both endiannesses, GPS, corrupt blocks). Needs Qt6 Core dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/exif-test.cpp" "$app/src/exif.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/exif-test"
"$work/exif-test"
