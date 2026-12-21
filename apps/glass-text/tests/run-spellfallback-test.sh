#!/bin/sh
# Build + run the spell-checker fallback harness.
# Needs Qt6 dev files (pkg-config) and moc. Honours TMPDIR.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/spellfallback-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml Qt6Gui Qt6Quick Qt6Widgets Qt6PrintSupport) \
    -o "$work/spellfallback-test"
QT_QPA_PLATFORM=offscreen "$work/spellfallback-test"
