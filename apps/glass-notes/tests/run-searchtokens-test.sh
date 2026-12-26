#!/bin/sh
# Backend batch929 search-tokens harness: real NotesBackend, temp
# XDG. Needs Qt6 Core/Gui/Qml/Quick dev files, OpenSSL and moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/searchtokens-test.cpp" "$app/src/backend.cpp" \
    "$app/src/notecrypto.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick libcrypto) \
    -o "$work/searchtokens-test"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    QT_QPA_PLATFORM=offscreen "$work/searchtokens-test"
