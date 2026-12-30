#!/bin/sh
# Build + run the FilesModel ACL-editing integration harness
# (real system.posix_acl_access setxattr, structured infoMap
# rows, refusals, read-only default ACL rows).
# Needs Qt6 Core/Gui/Qml dev files. Honours TMPDIR; HOME and
# XDG_CONFIG_HOME are throwaway so settings stay isolated.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$app/src" "$app/src/filesmodel.h" -o "$work/moc_filesmodel.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/acl-model-test.cpp" \
    "$app/src/filesmodel.cpp" "$app/src/archivebrowse.cpp" "$app/src/contextmenu.cpp" "$app/src/appinstall.cpp" "$app/src/docview.cpp" "$app/src/pathsafety.cpp" "$app/src/openwith.cpp" \
    "$app/src/savedsearch.cpp" "$app/src/grouping.cpp" \
    "$app/src/permissions.cpp" "$app/src/filekind.cpp" "$app/src/contentsniff.cpp" \
    "$app/src/tagscan.cpp" "$app/src/mimeicon.cpp" \
    "$work/moc_filesmodel.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/acl-model-test"
mkdir -p "$work/home" "$work/config"
HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
XDG_DATA_HOME="$work/home/.local/share" \
QT_QPA_PLATFORM=offscreen "$work/acl-model-test"
