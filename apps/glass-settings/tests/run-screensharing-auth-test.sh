#!/bin/sh
# Build + run the screen-sharing auth harness (security
# batch621): the wayvnc fallback unit must require
# authentication. Needs Qt6 Core/Gui/Qml/Quick dev files and
# moc. systemctl is a stateful stub (gnome-remote-desktop
# not-found so the wayvnc fallback runs; glass-screen-sharing
# enable/disable/is-active over flag files); wayvnc/nmcli/
# pactl are stubs. GLASS_SETTINGS_TEST_HARNESS=1 lets the
# temp-dir stubs resolve as trusted tools.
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
        "$here/screensharing-auth-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/screensharing-auth-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/screensharing-auth-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/screensharing-auth-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/config" "$work/data"
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
verb=""; unit=""
for a in "\$@"; do case "\$a" in
  --user|--now|--quiet|-p|LoadState|ActiveState) ;;
  *) if [ -z "\$verb" ]; then verb=\$a; else unit=\$a; fi ;;
esac; done
unit=\${unit%.service}
case "\$verb" in
  show)
    case "\$unit" in
      gnome-remote-desktop|cockpit.socket)
        printf 'LoadState=not-found\nActiveState=inactive\n' ;;
      *)
        printf 'LoadState=loaded\n'
        if [ -f "$work/active-\$unit" ]; then
          printf 'ActiveState=active\n'
        else printf 'ActiveState=inactive\n'; fi ;;
    esac ;;
  is-active)
    if [ -f "$work/active-\$unit" ]; then echo active
    else echo inactive; exit 3; fi ;;
  is-enabled)
    if [ -f "$work/enabled-\$unit" ]; then echo enabled
    else echo disabled; exit 1; fi ;;
  enable)
    touch "$work/enabled-\$unit" "$work/active-\$unit" ;;
  disable)
    rm -f "$work/enabled-\$unit" "$work/active-\$unit" ;;
  daemon-reload) ;;
esac
exit 0
EOF
for exe in wayvnc nmcli pactl; do
    printf '#!/bin/sh\nexit 0\n' > "$work/bin/$exe"
done
chmod +x "$work/bin"/*
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" \
    HOME="$work/home" XDG_DATA_HOME="$work/data" \
    XDG_CONFIG_HOME="$work/config" \
    QT_QPA_PLATFORM=offscreen "$work/screensharing-auth-test"
