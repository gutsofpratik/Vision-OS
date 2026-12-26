#!/bin/sh
# Build + run the exportCsv planted-link harness (security
# batch311). Needs Qt6 Core/Gui/Qml dev files (pkg-config) + moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/exportlink-test.cpp" "$app/src/backend.cpp" \
    "$app/src/columns.cpp" "$app/src/gpu.cpp" \
    "$app/src/sample.cpp" "$app/src/appmap.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/exportlink-test"
mkdir -p "$work/home"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
    XDG_DOCUMENTS_DIR="$work/home/Documents" \
    QT_QPA_PLATFORM=offscreen "$work/exportlink-test"
