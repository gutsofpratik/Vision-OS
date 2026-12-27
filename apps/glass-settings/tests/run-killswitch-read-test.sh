#!/bin/sh
# Security batch1125: kill switch row reads live unit activity,
# not enablement alone. Stateful systemctl stub (enabled/active
# marker files); other tools readSharingExtras touches are
# exit-0 stubs. Needs Qt6 dev files and moc.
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
        "$here/killswitch-read-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/killswitch-read-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/killswitch-read-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/killswitch-read-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/state/enabled" \
    "$work/state/active" "$work/etc"
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
verb=""; unit=""
for a in "\$@"; do case "\$a" in --user|--now|-p|LoadState|ActiveState) ;;
  *) if [ -z "\$verb" ]; then verb=\$a; else unit=\$a; fi ;;
esac; done
case "\$verb" in
  is-enabled)
    if [ -f "$work/state/enabled/\$unit" ]; then echo enabled; exit 0
    else echo disabled; exit 1; fi ;;
  is-active)
    if [ -f "$work/state/active/\$unit" ]; then echo active; exit 0
    else echo inactive; exit 3; fi ;;
  show)
    echo "LoadState=loaded"
    if [ -f "$work/state/active/\$unit" ]; then echo "ActiveState=active"
    else echo "ActiveState=inactive"; fi ;;
esac
exit 0
EOF
for exe in testparm net pactl nmcli bluetoothctl; do
    printf '#!/bin/sh\nexit 0\n' > "$work/bin/$exe"
done
chmod +x "$work/bin"/*
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" \
    HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
    XDG_DATA_HOME="$work/data" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    KILLSWITCH_STATE="$work/state" \
    QT_QPA_PLATFORM=offscreen "$work/killswitch-read-test"
