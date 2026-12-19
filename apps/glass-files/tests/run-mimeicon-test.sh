#!/bin/sh
# Build + run the mimeicon harness. Needs Qt6 Core/Gui/Quick dev
# files. Honours TMPDIR for the build dir. Offscreen platform:
# the provider check uses the real installed icon theme when
# one is present and reports SKIP when none is.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/mimeicon-test.cpp" "$app/src/mimeicon.cpp" \
    "$app/src/mimeiconprovider.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Quick) \
    -o "$work/mimeicon-test"
QT_QPA_PLATFORM=offscreen "$work/mimeicon-test"
