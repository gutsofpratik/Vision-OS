#!/bin/sh
# Build + run the KDE Connect plugin-rows backend harness. Needs
# Qt6 Core/Gui/Qml/Quick dev files (pkg-config) and moc.
# TMPDIR is honoured so a full /tmp can be routed elsewhere.
# pgrep/systemctl are stubbed so the harness never touches a real
# kdeconnectd: pgrep reports it only while the flag file exists,
# systemctl just logs its arguments for the restart checks.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/personalinputbackend.h" \
    -o "$work/moc_personalinputbackend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
    "$here/kdeconnect-test.cpp" "$app/src/personalinputbackend.cpp" \
    "$work/moc_personalinputbackend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
    -o "$work/kdeconnect-test"
mkdir -p "$work/bin" "$work/home"
cat > "$work/bin/pgrep" <<EOF
#!/bin/sh
[ -f "$work/kdeconnectd-running" ] && echo 4242 && exit 0
exit 1
EOF
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
echo "\$@" >> "$work/systemctl.log"
exit 0
EOF
chmod +x "$work/bin/pgrep" "$work/bin/systemctl"
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:$PATH" HOME="$work/home" \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    KDECONNECT_TEST_SYSTEMCTL_LOG="$work/systemctl.log" \
    KDECONNECT_TEST_RUNNING_FLAG="$work/kdeconnectd-running" \
    QT_QPA_PLATFORM=offscreen "$work/kdeconnect-test"
