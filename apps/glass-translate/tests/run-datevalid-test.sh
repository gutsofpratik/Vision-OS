#!/bin/sh
# Backend batch728 harness: Translate dateWord calendar validity.
# Needs Qt6 Core/Gui/Network/Qml dev files and moc; runs against
# a throwaway HOME so history/favourites/glossary stay clean.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/datevalid-test.cpp" "$app/src/backend.cpp" \
    "$app/src/languages.cpp" "$app/src/speech.cpp" \
    "$app/src/ocr.cpp" "$app/src/dictation.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Network Qt6Qml) \
    -o "$work/datevalid-test"
mkdir -p "$work/home"
HOME="$work/home" QT_QPA_PLATFORM=offscreen "$work/datevalid-test"
