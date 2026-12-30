#!/bin/sh
# Backend batch413 non-finite formula harness (not installed).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
src="$here/../src"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$src/backend.h" -o "$tmp/moc_backend.cpp"
g++ -std=c++17 -fPIC -I"$src" $(pkg-config --cflags Qt6Core Qt6Gui Qt6Qml) \
    "$here/formulanonfinite-test.cpp" "$src/backend.cpp" "$tmp/moc_backend.cpp" \
    $(pkg-config --libs Qt6Core Qt6Gui Qt6Qml) -o "$tmp/formulanonfinite-test"
timeout 15 "$tmp/formulanonfinite-test"
