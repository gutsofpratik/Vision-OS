#!/bin/sh
# Build + run the offline-dictionary harness (contractions,
# derived stems, sentence capitals, Listen speech core + process
# handling against a fake spd-say, image OCR core + process
# handling against a fake tesseract, dictation core + process
# handling against fake pw-record/whisper-cli and a fake ggml
# model under the throwaway HOME). Needs Qt6 Core/Gui/Qml dev
# files and moc; honours TMPDIR for the build dir. Runs against
# a throwaway HOME so history/favourites QSettings stay clean.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/translate-test.cpp" "$app/src/backend.cpp" "$app/src/languages.cpp" "$app/src/speech.cpp" \
    "$app/src/ocr.cpp" "$app/src/dictation.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Network Qt6Qml) \
    -o "$work/translate-test"
mkdir -p "$work/home"
HOME="$work/home" QT_QPA_PLATFORM=offscreen "$work/translate-test"
