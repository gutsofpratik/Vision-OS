#!/bin/sh
# Security batch66 handler-open harness: trusted xdg-open only,
# scrubbed env. Needs Qt6 Core/Gui/Qml/Multimedia/DBus dev + moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here"); root=$(dirname -- "$(dirname -- "$app")")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
"$moc" "$app/src/mpris.h" -o "$work/moc_mpris.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$root/common" "$here/openhandler-test.cpp" "$app/src/backend.cpp" "$app/src/libraryscan.cpp" "$app/src/lyrics.cpp" "$app/src/mpris.cpp" "$app/src/tracktags.cpp" "$app/src/tageditor.cpp" "$app/src/batchtags.cpp" "$work/moc_backend.cpp" "$work/moc_mpris.cpp" $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Multimedia Qt6DBus) -o "$work/openhandler-test"
QT_QPA_PLATFORM=offscreen "$work/openhandler-test"
