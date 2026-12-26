#!/bin/sh
# Security batch671: sender-bound notification replace/close.
# Needs Qt6 Core/Gui/Qml/DBus dev files + moc. No session bus:
# sender unique names are fed exactly as the adaptor passes them.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$shell/src" -I"$root/common" "$shell/src/notificationserver.h" \
    -o "$work/moc_notificationserver.cpp"
"$moc" -I"$shell/src" -I"$root/common" \
    "$shell/src/notificationserver.cpp" \
    -o "$work/notificationserver.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$shell/src" -I"$root/common" -I"$work" \
    "$here/notification-sender-test.cpp" \
    "$shell/src/notificationserver.cpp" \
    "$work/moc_notificationserver.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/notification-sender-test"
mkdir -p "$work/home"
HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=disabled: \
    "$work/notification-sender-test"
