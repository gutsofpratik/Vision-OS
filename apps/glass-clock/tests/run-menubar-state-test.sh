#!/bin/sh
# Build + run the menu-bar state harness. Needs Qt6 Core dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/menubar-state-test.cpp" "$app/src/menubarstate.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/menubar-state-test"
"$work/menubar-state-test"
