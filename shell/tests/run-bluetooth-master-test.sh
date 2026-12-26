#!/bin/sh
# Security batch970: Privacy > Bluetooth master OFF must stop
# the shell spawning bluetoothctl scan/devices/connect/power
# on (disconnect/power off stay allowed). Real
# SystemController, fake bluetoothctl in a temp dir via the
# documented GLASS_SHELL_TEST_HARNESS=1 route (trustedtool.h),
# throwaway HOME. Needs Qt6 Core/Gui/Qml/DBus dev + moc.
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
    "$here/bluetooth-master-test.cpp" \
    "$shell/src/notificationserver.cpp" \
    "$shell/src/systemcontroller.cpp" \
    "$shell/src/appsmodel.cpp" \
    "$shell/src/focusedapp.cpp" \
    "$work"/moc_*.cpp \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/bluetooth-master-test"
mkdir -p "$work/home" "$work/fakebin"
cat > "$work/fakebin/bluetoothctl" <<EOF
#!/bin/sh
echo "\$*" >> "$work/bt.log"
case "\$1" in
  devices) [ -z "\$2" ] && echo "Device AA:BB:CC:DD:EE:FF Test Headphones" ;;
  show) echo "Powered: yes" ;;
esac
exit 0
EOF
chmod +x "$work/fakebin/bluetoothctl"
: > "$work/bt.log"
HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
XDG_DATA_HOME="$work/home/.local/share" \
QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=/dev/null \
GLASS_SHELL_TEST_HARNESS=1 BT_FAKE_LOG="$work/bt.log" \
PATH="$work/fakebin:$PATH" \
    "$work/bluetooth-master-test"
