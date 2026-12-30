#!/bin/sh
# Backend batch668 runBuffer output-bound harness. Needs Qt6
# Core/Qml dev + moc + python3.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" "$here/runbuffer-output-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) -o "$work/runbuffer-output-test"
"$work/runbuffer-output-test"
