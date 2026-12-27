#!/bin/sh
# Security batch1130: tracker block must cover IPv6 as well as
# IPv4 in /etc/hosts, and a legacy IPv4-only block must not
# read ON. Fake pkexec (execs its arguments) in a temp dir;
# GLASS_SETTINGS_ETC_ROOT points the hosts file at the temp
# etc. Needs Qt6 dev files and moc.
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
        "$here/tracker-block-ipv6-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/tracker-block-ipv6-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/tracker-block-ipv6-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/tracker-block-ipv6-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/etc"
cat > "$work/bin/pkexec" <<'EOF'
#!/bin/sh
exec "$@"
EOF
chmod +x "$work/bin/pkexec"
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" \
    HOME="$work/home" XDG_CONFIG_HOME="$work/config" \
    XDG_DATA_HOME="$work/data" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    QT_QPA_PLATFORM=offscreen "$work/tracker-block-ipv6-test"
