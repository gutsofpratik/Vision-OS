#!/bin/sh
# Security batch980 focus-master test: real NotificationServer,
# throwaway HOME per scenario; Do Not Disturb on with per-mode
# Share Focus status on, Privacy > Focus master varied.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$shell/src" -I"$root/common" \
    "$shell/src/notificationserver.h" \
    -o "$work/moc_notificationserver.cpp"
# notificationserver.cpp carries its own adaptor Q_OBJECT and
# includes "notificationserver.moc" at its end.
"$moc" -I"$shell/src" -I"$root/common" \
    "$shell/src/notificationserver.cpp" \
    -o "$work/notificationserver.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$shell/src" -I"$root/common" -I"$work" \
    -include QtCore/QVariant -include QtCore/QVariantList \
    "$here/focus-master-test.cpp" \
    "$shell/src/notificationserver.cpp" \
    "$work/moc_notificationserver.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/focus-master-test"
for name in unset on off legacy-off off-clears share-off live-off; do
    d="$work/$name"; mkdir -p "$d/home" "$d/config" "$d/data"
    echo "== $name"
    HOME="$d/home" XDG_CONFIG_HOME="$d/config" \
    XDG_DATA_HOME="$d/data" QT_QPA_PLATFORM=offscreen \
    DBUS_SESSION_BUS_ADDRESS=/dev/null \
        timeout 20 "$work/focus-master-test" "$name"
done
echo "focus-master: ALL PASS"
