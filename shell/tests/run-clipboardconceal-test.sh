#!/bin/sh
# Security batch616: concealed clipboard copies (password-manager
# hint / concealed / transient types) must not enter the
# persistent Search clipboard history. Real SystemController on
# the offscreen clipboard, throwaway HOME. Needs Qt6
# Core/Gui/Qml/DBus dev files + moc. No session bus needed.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
for h in notificationserver systemcontroller appsmodel shellprefs focusedapp; do
    "$moc" -I"$shell/src" -I"$root/common" "$shell/src/$h.h" \
        -o "$work/moc_$h.cpp"
done
"$moc" -I"$shell/src" -I"$root/common" \
    "$shell/src/notificationserver.cpp" \
    -o "$work/notificationserver.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$shell/src" -I"$root/common" -I"$work" \
    -include QtCore/QVariant -include QtCore/QVariantList \
    "$here/clipboardconceal-test.cpp" \
    "$shell/src/notificationserver.cpp" \
    "$shell/src/systemcontroller.cpp" \
    "$shell/src/appsmodel.cpp" \
    "$shell/src/focusedapp.cpp" \
    "$work"/moc_*.cpp \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/clipboardconceal-test"
mkdir -p "$work/home"
HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
XDG_DATA_HOME="$work/home/.local/share" \
QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=/dev/null \
    "$work/clipboardconceal-test"
