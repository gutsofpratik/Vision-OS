#!/bin/sh
# Build + run the async extract-probe backend harness against the
# real zip/tar tools. Needs Qt6 Core/Qml dev files (pkg-config) and
# moc. Set TMPDIR to a roomy directory: the harness inflates a few
# hundred MiB of zeros (sparse) while probing/extracting.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/probe-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml) \
    -o "$work/probe-test"
"$work/probe-test"
