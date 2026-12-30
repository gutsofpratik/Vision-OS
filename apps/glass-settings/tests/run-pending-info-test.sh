#!/bin/sh
# Build + run the pending-info-rows backend harness (target
# disk UDC, warranty check/repair, AutoFill summary + manager,
# password sharing, Accessibility Shortcut). Needs Qt6
# Core/Gui/Qml/Quick dev files and moc. TMPDIR is honoured so
# a full /tmp can be routed elsewhere. glass-passwords and
# kwalletmanager6 are marker-dropping stubs; PATH is the stub
# dir plus system dirs, and the harness removes the
# glass-passwords stub to prove the honest absent failure (a
# real glass-passwords later in PATH would mask that one
# check; on the dev sandbox there is none).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
[ -x "$moc" ] || moc=/usr/lib/x86_64-linux-gnu/qt6/libexec/moc
"$moc" "$app/src/personalinputbackend.h" \
    -o "$work/moc_personalinputbackend.cpp"
if pkg-config --exists Qt6Core Qt6Gui Qt6Qml Qt6Quick 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        "$here/pending-info-test.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/pending-info-test"
else
    # Ubuntu Qt6 dev layout (no .pc files in some installs).
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" -I"$qtinc" \
        -I"$qtinc/QtCore" -I"$qtinc/QtGui" -I"$qtinc/QtQml" \
        -I"$qtinc/QtQuick" \
        "$here/pending-info-test.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/pending-info-test"
fi
mkdir -p "$work/bin" "$work/home/Documents" "$work/markers" \
    "$work/sys" "$work/etc"
for exe in glass-passwords kwalletmanager6; do
    cat > "$work/bin/$exe" <<EOF
#!/bin/sh
touch "$work/markers/$exe"
EOF
    chmod +x "$work/bin/$exe"
done
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" HOME="$work/home" \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    XDG_DOCUMENTS_DIR="$work/home/Documents" \
    GLASS_SETTINGS_SYS_ROOT="$work/sys" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    PENDING_TEST_DOCUMENTS="$work/home/Documents" \
    PENDING_TEST_BIN="$work/bin" \
    PENDING_TEST_MARKERS="$work/markers" \
    QT_QPA_PLATFORM=offscreen "$work/pending-info-test"
