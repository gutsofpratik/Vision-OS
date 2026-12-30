#!/bin/sh
# Build + run the FilesModel trusted terminal launch harness
# (security batch56): glass-terminal / xdg-terminal-exec /
# $TERMINAL shadows (non-temp dir, like ~/.local/bin) must
# never run; temp fake only under GLASS_FILES_TEST_HARNESS=1,
# env scrubbed. Needs Qt6 Core/Gui/Qml dev files. HOME/XDG are
# throwaway so settings/cache stay isolated.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
# Non-temp shadow (canonical path outside /tmp|/var/tmp|/dev/shm),
# like a real ~/.local/bin shadow.
shadow=$(mktemp -d "$HOME/.vision-sec56-shadow.XXXXXX")
trap 'rm -rf "$work" "$shadow"' EXIT
mkdir -p "$work/bin" "$work/linkbin" "$work/home" "$work/config" \
    "$work/cache" "$work/home/.local/share"
moc=$(qmake6 -query QT_HOST_LIBEXECS)/moc
"$moc" -I"$app/src" "$app/src/filesmodel.h" -o "$work/moc_filesmodel.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/trusted-terminal-test.cpp" \
    "$app/src/filesmodel.cpp" "$app/src/contextmenu.cpp" "$app/src/appinstall.cpp" "$app/src/docview.cpp" "$app/src/pathsafety.cpp" "$app/src/archivebrowse.cpp" \
    "$app/src/openwith.cpp" "$app/src/savedsearch.cpp" \
    "$app/src/grouping.cpp" "$app/src/permissions.cpp" \
    "$app/src/tagscan.cpp" "$app/src/mimeicon.cpp" \
    "$app/src/filekind.cpp" "$app/src/contentsniff.cpp" \
    "$work/moc_filesmodel.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/trusted-terminal-test"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
XDG_CACHE_HOME="$work/cache" \
XDG_DATA_HOME="$work/home/.local/share" \
TERM_SHADOW_BIN="$shadow" TERM_TEMP_BIN="$work/bin" \
TERM_LINK_BIN="$work/linkbin" TERM_WORK="$work" \
QT_QPA_PLATFORM=offscreen "$work/trusted-terminal-test"
