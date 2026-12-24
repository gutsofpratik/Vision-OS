#!/bin/sh
# Security batch386 password-hint bounded-read harness.
# Needs Qt6 Core/Gui/Qml/DBus dev files + moc. Each phase runs
# against its own throwaway HOME, timeout-guarded: a FIFO or
# symlinked ~/.vision-hint must not hang or leak on the lock
# screen.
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
    "$here/passwordhint-test.cpp" \
    "$shell/src/notificationserver.cpp" \
    "$shell/src/systemcontroller.cpp" \
    "$shell/src/appsmodel.cpp" \
    "$shell/src/focusedapp.cpp" \
    "$work"/moc_*.cpp \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/passwordhint-test"
for phase in normal symlink fifo missing; do
    echo "== $phase"
    mkdir -p "$work/home-$phase"
    HOME="$work/home-$phase" \
    XDG_CONFIG_HOME="$work/home-$phase/.config" \
    XDG_DATA_HOME="$work/home-$phase/.local/share" \
    QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=/dev/null \
        timeout 20 "$work/passwordhint-test" "$phase"
done
echo "ALL PASS"
