#!/bin/sh
# Build + run the file-chooser portal name harness (security
# batch431). Needs Qt6 Core dev files (pkg-config).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/portalnames-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/portalnames-test"
"$work/portalnames-test"
