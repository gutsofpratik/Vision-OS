#!/bin/sh
# Build + run the copy-summary harness (units, stale/alert honesty,
# omitted-field handling). Needs Qt6 Core dev files. Honours TMPDIR
# for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# pkg-config when available; Debian/Ubuntu Qt6 ships CMake configs
# without .pc files, so fall back to the multiarch include/lib paths.
if pkg-config --exists Qt6Core 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        "$here/summary-test.cpp" "$app/src/summary.cpp" \
        "$app/src/placeorder.cpp" "$app/src/units.cpp" "$app/src/derived.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/summary-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        -I"$qtinc" -I"$qtinc/QtCore" \
        "$here/summary-test.cpp" "$app/src/summary.cpp" \
        "$app/src/placeorder.cpp" "$app/src/units.cpp" "$app/src/derived.cpp" \
        -lQt6Core -o "$work/summary-test"
fi
"$work/summary-test"
