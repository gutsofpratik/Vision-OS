#!/bin/sh
# Build + run the Stealth/Lockdown IPv6 ping harness. Needs
# Qt6 Core/Gui/Qml/Quick dev files and moc. The fake pkexec
# lives in a temp dir in PATH and only runs under the
# explicit GLASS_SETTINGS_TEST_HARNESS=1 opt-in the harness
# sets; it refuses any script still naming the real /proc or
# /etc so a regression cannot write the host sysctls.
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
        "$here/stealth-ipv6-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/stealth-ipv6-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/stealth-ipv6-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/stealth-ipv6-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/etc" "$work/proc" \
    "$work/sys/bus/usb/devices"
cat > "$work/bin/pkexec" <<'EOF'
#!/bin/sh
for a in "$@"; do
  case "$a" in
    *"> /proc/"*|*"> /etc/"*|*"mkdir -p /etc/"*)
      echo "refusing real-path script: $a" >&2; exit 1 ;;
  esac
done
exec "$@"
EOF
chmod +x "$work/bin/pkexec"
PATH="$work/bin:/usr/bin:/bin" HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    GLASS_SETTINGS_PROC_ROOT="$work/proc" \
    GLASS_SETTINGS_SYS_ROOT="$work/sys" \
    QT_QPA_PLATFORM=offscreen "$work/stealth-ipv6-test"
