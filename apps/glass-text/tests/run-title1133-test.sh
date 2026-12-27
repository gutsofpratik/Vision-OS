#!/bin/sh
# Build + run the batch1133 title-case harness.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Core 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        "$here/title1133-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/title1133-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        -I"$qtinc" -I"$qtinc/QtCore" \
        "$here/title1133-test.cpp" \
        -lQt6Core -o "$work/title1133-test"
fi
"$work/title1133-test"
