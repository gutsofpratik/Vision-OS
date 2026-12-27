#!/bin/sh
# Build + run the Samba guest-scope harness (batch1071).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/sambaguest-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/sambaguest-test"
"$work/sambaguest-test"
