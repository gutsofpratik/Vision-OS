#!/bin/sh
# Backend batch483 Camera recent-photos harness. Needs Qt6
# Core/Gui dev. Timeout guards any FIFO-open regression.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/recentphotos-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/recentphotos-test"
QT_QPA_PLATFORM=offscreen timeout 60 "$work/recentphotos-test"
