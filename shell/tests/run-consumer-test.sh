#!/bin/sh
# Build + run the shell-consumer harness against a throwaway XDG
# home. Needs Qt6 Core/Gui/Qml/DBus dev files + moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc="$(pkg-config --variable=libexecdir Qt6Core)/moc"
[ -x "$moc" ] || moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
for h in notificationserver systemcontroller appsmodel shellprefs focusedapp; do
    "$moc" -I"$shell/src" -I"$root/common" "$shell/src/$h.h" \
        -o "$work/moc_$h.cpp"
done
# notificationserver.cpp carries its own adaptor Q_OBJECT and
# includes "notificationserver.moc" at its end.
"$moc" -I"$shell/src" -I"$root/common" \
    "$shell/src/notificationserver.cpp" \
    -o "$work/notificationserver.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$shell/src" -I"$root/common" -I"$work" \
    -include QtCore/QVariant -include QtCore/QVariantList \
    "$here/consumer-test.cpp" \
    "$shell/src/notificationserver.cpp" \
    "$shell/src/systemcontroller.cpp" \
    "$shell/src/appsmodel.cpp" \
    "$shell/src/focusedapp.cpp" \
    "$work"/moc_*.cpp \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/consumer-test"
mkdir -p "$work/home" "$work/tmp"
export TMPDIR="$work/tmp"
HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
XDG_DATA_HOME="$work/home/.local/share" \
QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=/dev/null \
    "$work/consumer-test"
