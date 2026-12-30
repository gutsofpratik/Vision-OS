#!/bin/sh
# Backend batch478 Screenshot recents-list harness. Needs Qt6
# Core/Gui/Qml dev + moc. Timeout guards any FIFO-open regression.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" "$here/shotrecents-test.cpp" "$app/src/backend.cpp" "$app/src/captureoptions.cpp" "$work/moc_backend.cpp" $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) -o "$work/shotrecents-test"
QT_QPA_PLATFORM=offscreen timeout 60 "$work/shotrecents-test"
