#!/bin/sh
# Build + run the Messages diacritic-search harness (backend
# batch873). Needs Qt6 Core/Qml dev files (pkg-config) and moc.
# XDG dirs are throwaway.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/diacriticsearch-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml) \
    -o "$work/diacriticsearch-test"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    "$work/diacriticsearch-test"
echo "diacriticsearch: ALL PASS"
