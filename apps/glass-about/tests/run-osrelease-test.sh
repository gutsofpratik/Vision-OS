#!/bin/sh
# Build + run the os-release parser harness (Qt6 Core only).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/osrelease-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/osrelease-test"
"$work/osrelease-test"
