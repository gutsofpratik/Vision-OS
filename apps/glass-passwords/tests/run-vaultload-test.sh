#!/bin/sh
# Build + run the Passwords vault-load harness (batch463+466 merged).
# Needs Qt6 Core/Qml/Gui dev files (pkg-config) and moc.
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
    "$here/vaultload-test.cpp" "$app/src/backend.cpp" \
    "$app/src/totp.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml Qt6Gui) \
    -o "$work/vaultload-test"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    timeout 30 "$work/vaultload-test"
