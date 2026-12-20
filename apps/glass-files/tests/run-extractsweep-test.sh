#!/bin/sh
# Build + run the fd-relative extraction-sweep unit harness
# (symlink-swap / identity-pinned removal, batch22 P2-5).
# Needs Qt6 Core dev files only.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/extractsweep-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/extractsweep-test"
"$work/extractsweep-test"
