#!/bin/sh
# Build + run the compat menu publish-auth integration test
# under a private session bus. Needs Qt6 Core/DBus dev + moc
# + dbus-run-session.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$shell/src" -I"$root/common" "$shell/src/focusedapp.h" \
    -o "$work/moc_focusedapp.cpp"
"$moc" -I"$root/apps/glass-ui/src" -I"$root/common" \
    "$root/apps/glass-ui/src/glassappmenu.h" \
    -o "$work/moc_glassappmenu.cpp"
"$moc" -I"$shell/src" -I"$root/apps/glass-ui/src" \
    -I"$root/common" "$here/menu-auth-test.cpp" \
    -o "$work/menu-auth-test.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$shell/src" -I"$root/apps/glass-ui/src" \
    -I"$root/common" -I"$work" \
    "$here/menu-auth-test.cpp" \
    "$shell/src/focusedapp.cpp" \
    "$root/apps/glass-ui/src/glassappmenu.cpp" \
    "$work/moc_focusedapp.cpp" \
    "$work/moc_glassappmenu.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/menu-auth-test"
mkdir -p "$work/home"
HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
XDG_DATA_HOME="$work/home/.local/share" \
QT_QPA_PLATFORM=offscreen \
    dbus-run-session -- "$work/menu-auth-test"
