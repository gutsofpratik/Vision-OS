#!/bin/sh
# Build + run the airplane/Bluetooth backend harness
# (security batch1110). Stateful nmcli + bluetoothctl stubs
# (flag files in the work dir, calls logged); cupsctl /
# systemctl / resolvectl / ip are quiet stubs so the
# readNetwork chain settles without pane errors. Needs Qt6
# Core/Gui/Qml/Quick dev files and moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
[ -x "$moc" ] || moc=/usr/lib/x86_64-linux-gnu/qt6/libexec/moc
"$moc" "$app/src/settingsbackend.h" \
    -o "$work/moc_settingsbackend.cpp"
"$moc" "$app/src/personalinputbackend.h" \
    -o "$work/moc_personalinputbackend.cpp"
if pkg-config --exists Qt6Core Qt6Gui Qt6Qml Qt6Quick 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        "$here/airplane-bluetooth-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/airplane-bluetooth-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/airplane-bluetooth-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/airplane-bluetooth-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/etc"
touch "$work/bt-powered"
cat > "$work/bin/nmcli" <<EOF
#!/bin/sh
echo "\$@" >> "$work/nmcli.log"
case " \$* " in
  *" radio all off "*) touch "$work/radio-off" ;;
  *" radio all on "*) rm -f "$work/radio-off" ;;
  *" WIFI,WWAN "*)
    if [ -f "$work/radio-off" ]; then echo 'disabled:disabled'
    else echo 'enabled:enabled'; fi ;;
  *" WIFI "*)
    if [ -f "$work/radio-off" ]; then echo disabled
    else echo enabled; fi ;;
esac
exit 0
EOF
cat > "$work/bin/bluetoothctl" <<EOF
#!/bin/sh
echo "\$@" >> "$work/bluetoothctl.log"
if [ -f "$work/bt-absent" ]; then
  echo 'No default controller available'; exit 0
fi
case "\$1" in
  show)
    if [ -f "$work/bt-garbage" ]; then echo '???'; exit 0; fi
    echo 'Controller 00:11:22:33:44:55 (public)'
    if [ -f "$work/bt-powered" ]; then echo '	Powered: yes'
    else echo '	Powered: no'; fi
    echo '	Discoverable: no'
    echo '	Pairable: yes' ;;
  power)
    if [ -f "$work/bt-fail-power" ]; then
      echo 'Failed to set power off'; exit 0
    fi
    if [ "\$2" = off ]; then rm -f "$work/bt-powered"
    else touch "$work/bt-powered"; fi
    echo "Changing power \$2 succeeded" ;;
  devices) ;;
esac
exit 0
EOF
for tool in cupsctl systemctl resolvectl ip; do
    printf '#!/bin/sh\nexit 0\n' > "$work/bin/$tool"
done
chmod +x "$work/bin"/*
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" \
    HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    AIRPLANE_TEST_WORK="$work" \
    QT_QPA_PLATFORM=offscreen "$work/airplane-bluetooth-test"
