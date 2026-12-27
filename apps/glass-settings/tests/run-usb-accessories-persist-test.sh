#!/bin/sh
# Build + run the USB accessories persistence backend harness
# (security batch1120). Fixture sys/etc roots; pkexec execs
# its arguments against them, systemctl/nmcli/pactl are quiet
# stubs so the readSecurityExtras chain settles. Needs Qt6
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
        "$here/usb-accessories-persist-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/usb-accessories-persist-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/usb-accessories-persist-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/usb-accessories-persist-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/etc" "$work/sys"
cat > "$work/bin/pkexec" <<'EOF'
#!/bin/sh
exec "$@"
EOF
cat > "$work/bin/systemctl" <<'EOF'
#!/bin/sh
case " $* " in
  *" is-enabled "*) echo disabled; exit 1 ;;
  *" is-active "*) echo inactive; exit 3 ;;
  *" show "*)
    echo 'LoadState=not-found'; echo 'ActiveState=inactive' ;;
esac
exit 0
EOF
for tool in nmcli pactl; do
    printf '#!/bin/sh\nexit 0\n' > "$work/bin/$tool"
done
chmod +x "$work/bin"/*
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" \
    HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_SYS_ROOT="$work/sys" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    QT_QPA_PLATFORM=offscreen "$work/usb-accessories-persist-test"
