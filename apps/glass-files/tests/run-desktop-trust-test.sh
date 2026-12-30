#!/bin/sh
# Security batch1055: downloaded .desktop launcher trust gate.
# Needs Qt6 Core/Gui/Qml dev files. Throwaway HOME/XDG.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(qmake6 -query QT_HOST_LIBEXECS)/moc
"$moc" -I"$app/src" "$app/src/filesmodel.h" -o "$work/moc_filesmodel.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/desktop-trust-test.cpp" \
    "$app/src/filesmodel.cpp" "$app/src/appinstall.cpp" "$app/src/docview.cpp" "$app/src/pathsafety.cpp" "$app/src/openwith.cpp" \
    "$app/src/savedsearch.cpp" "$app/src/grouping.cpp" \
    "$app/src/permissions.cpp" "$app/src/tagscan.cpp" \
    "$app/src/mimeicon.cpp" "$app/src/filekind.cpp" \
    "$app/src/contentsniff.cpp" "$app/src/archivebrowse.cpp" "$app/src/contextmenu.cpp" \
    "$work/moc_filesmodel.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/desktop-trust-test"
mkdir -p "$work/home" "$work/config"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
XDG_CACHE_HOME="$work/cache" \
QT_QPA_PLATFORM=offscreen "$work/desktop-trust-test"
