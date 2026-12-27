#!/bin/sh
# Security batch1080 pure-logic harness (NOT VM proof).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/remotelogin-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/remotelogin-test"
"$work/remotelogin-test"
