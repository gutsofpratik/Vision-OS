#!/bin/sh
# Build + run the video-recording harness. The VideoRec rules
# need only Qt6 Core; when Qt6 Multimedia dev files are present
# the backend integration cases (idle stop, no-camera refusal)
# are compiled in too, like run-burst-test.sh.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Multimedia; then
    moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
    [ -x "$moc" ] || moc=$(command -v moc)
    "$moc" -I"$app/src" -I"$app/../../common" $(pkg-config --cflags Qt6Core Qt6Gui Qt6Qml) \
        "$app/src/backend.h" -o "$work/moc_backend.cpp"
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -DVIDEOREC_WITH_BACKEND \
        -I"$app/src" -I"$app/../../common" "$here/videorec-test.cpp" "$app/src/backend.cpp" \
        "$work/moc_backend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Multimedia) \
        -o "$work/videorec-test"
else
    echo "Qt6Multimedia dev files not found: VideoRec rules only" >&2
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
        "$here/videorec-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/videorec-test"
fi
mkdir -p "$work/data" "$work/config" "$work/pictures"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    QT_QPA_PLATFORM=offscreen "$work/videorec-test"
