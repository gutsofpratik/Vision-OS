#!/bin/sh
# Build + run the context-menu harness. Needs Qt6 Core dev files.
# Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/contextmenu-test.cpp" "$app/src/contextmenu.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/contextmenu-test"
"$work/contextmenu-test"
python3 "$here/contextmenu-guard-test.py"
