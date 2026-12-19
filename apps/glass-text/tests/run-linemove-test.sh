#!/bin/sh
# Build + run the Move / Duplicate Lines harness (src/linemove.h).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Core 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        "$here/linemove-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/linemove-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        -I"$qtinc" -I"$qtinc/QtCore" \
        "$here/linemove-test.cpp" \
        -lQt6Core -o "$work/linemove-test"
fi
"$work/linemove-test"
