#!/bin/sh
# Build + run the Live Text harness (pref gate, --list-langs and
# language choice, async OCR pipeline against a fake tesseract,
# cancel/timeout, missing-tesseract state, and real OCR when the
# machine has tesseract). Needs Qt6 Core/Gui/Qml dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
[ -x "$moc" ] || moc=$(command -v moc)
"$moc" -I"$app/src" $(pkg-config --cflags Qt6Core Qt6Gui Qt6Qml) \
    "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
    "$here/livetext-test.cpp" "$app/src/backend.cpp" \
    "$app/src/livetext.cpp" "$app/src/exif.cpp" \
    "$app/src/selection.cpp" "$app/src/duplicates.cpp" \
    "$app/src/places.cpp" "$app/src/people.cpp" \
    "$app/src/autolibrary.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/livetext-test"
mkdir -p "$work/config" "$work/tmp"
XDG_CONFIG_HOME="$work/config" TMPDIR="$work/tmp" \
    QT_QPA_PLATFORM=offscreen "$work/livetext-test"
