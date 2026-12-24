#!/bin/sh
# Build + run the resident-socket read harness (security
# batch591) against a throwaway XDG runtime dir. Needs Qt6
# Core/Gui/Qml/Quick dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
common=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/runtime" "$work/home"
chmod 700 "$work/runtime"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$common" \
    "$here/resident-read-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
    -o "$work/resident-read-test"
HOME="$work/home" XDG_RUNTIME_DIR="$work/runtime" \
QT_QPA_PLATFORM=offscreen \
    timeout 30 "$work/resident-read-test"
