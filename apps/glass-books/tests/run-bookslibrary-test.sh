#!/bin/sh
# Backend batch468 Books library-scan harness. Needs Qt6
# Core/Qml dev + moc. Timeout guards the FIFO-hang regression.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" "$here/bookslibrary-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" $(pkg-config --cflags --libs Qt6Core Qt6Qml) -o "$work/bookslibrary-test"
timeout 60 "$work/bookslibrary-test"
