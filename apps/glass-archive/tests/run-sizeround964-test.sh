#!/bin/sh
# Backend batch964 Archive/About/Screenshot size-rounding
# harness. Needs Qt6 Core/Gui/Qml dev + moc; offscreen, sparse
# boundary-size files in a temp HOME. The test lives with
# Archive (its sources are the primary surface) and also
# compiles the Screenshot and About backends.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
apps=$(dirname -- "$app")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_archive.cpp"
"$moc" "$apps/glass-screenshot/src/backend.h" -o "$work/moc_shot.cpp"
"$moc" "$apps/glass-about/src/backend.h" -o "$work/moc_about.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/sizeround964-test.cpp" "$app/src/backend.cpp" \
    "$apps/glass-screenshot/src/backend.cpp" \
    "$apps/glass-screenshot/src/captureoptions.cpp" \
    "$apps/glass-about/src/backend.cpp" \
    "$work/moc_archive.cpp" "$work/moc_shot.cpp" "$work/moc_about.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/sizeround964-test"
QT_QPA_PLATFORM=offscreen timeout 60 "$work/sizeround964-test"
