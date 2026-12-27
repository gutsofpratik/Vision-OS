#!/bin/sh
# Security batch1085 pure-logic harness (NOT VM proof).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/bluetoothsharing-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/bluetoothsharing-test"
"$work/bluetoothsharing-test"
