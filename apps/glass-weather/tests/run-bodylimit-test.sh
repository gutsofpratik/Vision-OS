#!/bin/sh
# Build + run the Weather body-cap harness (security batch119).
# Needs Qt6 Core/Network dev files (pkg-config).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/bodylimit-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Network) \
    -o "$work/bodylimit-test"
"$work/bodylimit-test"
