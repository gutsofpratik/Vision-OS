#!/bin/sh
# Build + run the Code encoding (batch1038) harness.
# Needs Qt6 Core/Qml dev files (pkg-config) and moc. HOME and
# TMPDIR are throwaway, so recents land in the temp dir only.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/encoding-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/encoding-test"
mkdir -p "$work/home"
HOME="$work/home" XDG_DATA_HOME="$work/home/.local/share" \
    QT_QPA_PLATFORM=offscreen "$work/encoding-test"
