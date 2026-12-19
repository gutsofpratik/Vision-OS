#!/bin/sh
# Build + run the video effect export rules harness
# (src/videoeffect.h): filter strings, validation, naming,
# ffmpeg argument lists. When ffmpeg is installed the harness
# also exports a real generated clip in Mono/Sepia/Vivid with
# those exact arguments and pixel-checks the results (SKIP
# printed when absent). Needs Qt6 Core/Gui dev files (the
# stills effects header is QtGui). Honours TMPDIR.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/videoeffect-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/videoeffect-test"
QT_QPA_PLATFORM=offscreen "$work/videoeffect-test"
