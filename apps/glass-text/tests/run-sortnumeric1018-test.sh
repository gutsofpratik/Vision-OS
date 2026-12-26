#!/bin/sh
# Backend batch1018 sort-numeric grammar harness (not installed).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Core 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        "$here/sortnumeric1018-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/sortnumeric1018-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
        -I"$qtinc" -I"$qtinc/QtCore" \
        "$here/sortnumeric1018-test.cpp" \
        -lQt6Core -o "$work/sortnumeric1018-test"
fi
"$work/sortnumeric1018-test"
