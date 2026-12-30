#!/bin/sh
# Build + run the Open With chooser icon integration harness
# (app iconUrl resolution + mid-session theme-switch cache
# invalidation). Needs Qt6 Core/Gui/Qml dev files. Honours
# TMPDIR; HOME and XDG_CONFIG_HOME are throwaway so settings
# stay isolated (fixture XDG dirs are set by the test itself).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(qmake6 -query QT_HOST_LIBEXECS)/moc
"$moc" -I"$app/src" "$app/src/filesmodel.h" -o "$work/moc_filesmodel.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/openwith-icon-model-test.cpp" \
    "$app/src/filesmodel.cpp" "$app/src/archivebrowse.cpp" "$app/src/contextmenu.cpp" "$app/src/appinstall.cpp" "$app/src/docview.cpp" "$app/src/pathsafety.cpp" "$app/src/openwith.cpp" \
    "$app/src/savedsearch.cpp" "$app/src/grouping.cpp" \
    "$app/src/permissions.cpp" "$app/src/tagscan.cpp" "$app/src/mimeicon.cpp" "$app/src/filekind.cpp" "$app/src/contentsniff.cpp" \
    "$work/moc_filesmodel.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/openwith-icon-model-test"
mkdir -p "$work/home" "$work/config"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
XDG_DATA_HOME="$work/home/.local/share" \
QT_QPA_PLATFORM=offscreen "$work/openwith-icon-model-test"
