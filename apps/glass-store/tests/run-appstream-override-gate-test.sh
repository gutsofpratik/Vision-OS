#!/bin/sh
# Security batch666 harness: GLASS_STORE_APPSTREAM_DIRS fixture
# override must stay inert in production (no harness opt-in).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/appstream-override-gate-test.cpp" "$app/src/appstream.cpp" \
    $(pkg-config --cflags --libs Qt6Core) -lz \
    -o "$work/appstream-override-gate-test"
mkdir -p "$work/home"
HOME="$work/home" "$work/appstream-override-gate-test"
