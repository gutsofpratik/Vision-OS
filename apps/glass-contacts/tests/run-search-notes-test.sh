#!/bin/sh
# Contacts search-notes harness: real ContactsBackend, temp HOME/XDG.
# Needs Qt6 Core/Qml dev + moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/data" "$work/config"
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/search-notes-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/search-notes-test"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    HOME="$work/home" "$work/search-notes-test"
