#!/bin/sh
# Build + run the VT grid harness (OSC 133 prompt marks, scrollback
# stability, UTF-8 OSC, kitty graphics). Needs Qt6 Core+Gui dev
# files (QImage PNG decode) and zlib (kitty o=z). Honours TMPDIR
# for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# pkg-config when available; Debian/Ubuntu Qt6 ships CMake configs
# without .pc files, so fall back to the multiarch include/lib paths.
if pkg-config --exists Qt6Core Qt6Gui zlib 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        "$here/vtgrid-test.cpp" "$app/src/vtgrid.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui zlib) \
        -o "$work/vtgrid-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        "$here/vtgrid-test.cpp" "$app/src/vtgrid.cpp" \
        -lQt6Core -lQt6Gui -lz -o "$work/vtgrid-test"
fi
"$work/vtgrid-test"
