#!/bin/sh
# Build + run the batch1185 Notes store-private harness.
# Needs Qt6 Core/Gui/Qml/Quick dev files (pkg-config), OpenSSL
# and moc. timeout bounds the red FIFO-constructor hang.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/storeprivate-batch1185-test.cpp" "$app/src/backend.cpp" \
    "$app/src/notecrypto.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick libcrypto) \
    -o "$work/storeprivate-test"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    QT_QPA_PLATFORM=offscreen timeout 30 "$work/storeprivate-test"
