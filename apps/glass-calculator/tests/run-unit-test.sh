#!/bin/sh
# Build + run the unit-conversion backend harness (Math Notes +
# expression evaluator). Needs Qt6 Core/Gui/Qml dev files
# (pkg-config) and moc. Honours TMPDIR for the build directory.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/unit-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/unit-test"
XDG_CONFIG_HOME="$work/config" "$work/unit-test"
