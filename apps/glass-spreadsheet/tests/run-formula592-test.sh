#!/bin/sh
# Frontend batch592 formula/file harness (not installed).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
src="$here/../src"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$src/backend.h" -o "$tmp/moc_backend.cpp"
g++ -std=c++17 -fPIC -I"$src" $(pkg-config --cflags Qt6Core Qt6Gui Qt6Qml) \
    "$here/formula592-test.cpp" "$src/backend.cpp" "$tmp/moc_backend.cpp" \
    $(pkg-config --libs Qt6Core Qt6Gui Qt6Qml) -o "$tmp/formula592-test"
QT_QPA_PLATFORM=offscreen timeout 15 "$tmp/formula592-test"
