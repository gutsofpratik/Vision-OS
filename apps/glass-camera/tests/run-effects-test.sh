#!/bin/sh
# Build + run the photo-effects pixel harness. Needs Qt6 Core/Gui
# dev files (pkg-config); no camera, no QtMultimedia.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/effects-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/effects-test"
QT_QPA_PLATFORM=offscreen "$work/effects-test"
