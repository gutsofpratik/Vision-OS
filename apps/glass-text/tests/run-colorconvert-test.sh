#!/bin/sh
# Build + run the depth harness (src/depth2.h (colorConvert)).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Core 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        "$here/colorconvert-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/colorconvert-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        -I"$qtinc" -I"$qtinc/QtCore" \
        "$here/colorconvert-test.cpp" \
        -lQt6Core -o "$work/colorconvert-test"
fi
"$work/colorconvert-test"
