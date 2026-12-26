#!/bin/sh
# Build + run the resident-socket peer harness (security
# batch726) against a throwaway XDG runtime dir. Needs Qt6
# Core/Gui/Qml/Quick dev files and python3 (foreign peer).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
common=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/runtime" "$work/home"
chmod 700 "$work/runtime"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$common" \
    "$here/resident-peer-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
    -o "$work/resident-peer-test"
HOME="$work/home" XDG_RUNTIME_DIR="$work/runtime" \
QT_QPA_PLATFORM=offscreen \
    timeout 30 "$work/resident-peer-test" /home/user/SecretFolder
