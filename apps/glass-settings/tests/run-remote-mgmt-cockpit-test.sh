#!/bin/sh
# Build + run the remote-management/Cockpit backend harness
# (security batch1115). Stateful systemctl + pkexec stubs
# (flag files in the work dir, calls logged); nmcli/pactl
# are quiet stubs so the readSharingExtras chain settles.
# Needs Qt6 Core/Gui/Qml/Quick dev files and moc.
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
        "$here/remote-mgmt-cockpit-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/remote-mgmt-cockpit-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/remote-mgmt-cockpit-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/remote-mgmt-cockpit-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/etc"
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
echo "\$@" >> "$work/systemctl.log"
# Last argument is the unit for show/is-enabled/enable/stop.
unit=""
for a in "\$@"; do unit="\$a"; done
case " \$* " in
  *" show "*)
    if [ -f "$work/\$unit-garbage" ]; then
      echo 'LoadState=???'; echo 'ActiveState=???'; exit 0
    fi
    if [ -f "$work/\$unit-absent" ]; then
      echo 'LoadState=not-found'; echo 'ActiveState=inactive'
      exit 0
    fi
    echo 'LoadState=loaded'
    if [ -f "$work/\$unit-active" ]; then
      echo 'ActiveState=active'
    else
      echo 'ActiveState=inactive'
    fi
    exit 0 ;;
  *" is-enabled "*)
    echo disabled; exit 1 ;;
  *" enable --now "*)
    touch "$work/\$unit-active"; exit 0 ;;
  *" disable --now "*)
    rm -f "$work/\$unit-active"; exit 0 ;;
  *" stop "*)
    if [ "\$unit" = cockpit.service ] \\
        && [ -f "$work/svc-stop-fail" ]; then
      echo 'Failed to stop cockpit.service' >&2; exit 1
    fi
    rm -f "$work/\$unit-active"; exit 0 ;;
  *" is-active "*)
    if [ -f "$work/\$unit-active" ]; then echo active; exit 0
    else echo inactive; exit 3; fi ;;
esac
exit 0
EOF
cat > "$work/bin/pkexec" <<'EOF'
#!/bin/sh
exec "$@"
EOF
for tool in nmcli pactl; do
    printf '#!/bin/sh\nexit 0\n' > "$work/bin/$tool"
done
chmod +x "$work/bin"/*
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" \
    HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    REMOTE_MGMT_TEST_WORK="$work" \
    QT_QPA_PLATFORM=offscreen "$work/remote-mgmt-cockpit-test"
