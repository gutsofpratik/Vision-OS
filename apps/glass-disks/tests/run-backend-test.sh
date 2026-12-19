#!/bin/sh
# Build + run the disks backend harness (async lsblk, guards, job
# cancel, reveal/copy/info). Needs Qt6 Core/Qml/Gui dev files and moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/backend-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml Qt6Gui) \
    -o "$work/backend-test"
"$work/backend-test"
