#!/bin/sh
# Backend batch934 Disks size-rounding harness. Needs Qt6
# Core/Qml/Gui dev + moc; offscreen, fake lsblk via the
# GLASS_DISKS_TEST_HARNESS gate in a temp dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" "$here/sizeround-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" $(pkg-config --cflags --libs Qt6Core Qt6Qml Qt6Gui) -o "$work/sizeround-test"
QT_QPA_PLATFORM=offscreen timeout 60 "$work/sizeround-test"
