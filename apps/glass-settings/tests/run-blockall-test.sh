#!/bin/sh
# Security batch1075 block-all harness: pure logic in
# src/blockall.h (ufw policy parse, effective state, pkexec
# script). Needs Qt6 Core dev files. Harness is NOT VM proof.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Core 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC "$here/blockall-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/blockall-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$qtinc" -I"$qtinc/QtCore" \
        "$here/blockall-test.cpp" -lQt6Core \
        -o "$work/blockall-test"
fi
"$work/blockall-test"
