#!/bin/sh
# Build + run the wallpaper-apply harness against a throwaway
# XDG home. Needs Qt6 Core/Gui dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
common=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$common" \
    "$here/wallpaper-apply-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/wallpaper-apply-test"
mkdir -p "$work/home"
HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
XDG_DATA_HOME="$work/home/.local/share" \
QT_QPA_PLATFORM=offscreen \
    "$work/wallpaper-apply-test"
