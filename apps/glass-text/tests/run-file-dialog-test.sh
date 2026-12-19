#!/bin/sh
# Build + run the file-dialog harness (src/filedialog.h).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Core 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        "$here/file-dialog-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/file-dialog-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        -I"$qtinc" -I"$qtinc/QtCore" \
        "$here/file-dialog-test.cpp" \
        -lQt6Core -o "$work/file-dialog-test"
fi
"$work/file-dialog-test"
