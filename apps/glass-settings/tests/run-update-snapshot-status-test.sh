#!/bin/sh
# Build + run the update snapshot-status harness (security
# batch22 P2-4): fake pkexec/snapper/pacman in a temp dir at the
# front of PATH (GLASS_SETTINGS_TEST_HARNESS=1 opt-in), exit
# codes steered through marker files, mounts faked via
# GLASS_SETTINGS_PROC_MOUNTS. Skips when a real trusted
# pkexec/pacman/snapper exists, since trustedExe would then
# legitimately prefer the system tool over the fake. Needs Qt6
# Core/Gui/Qml/Quick dev files and moc.
set -eu
for tool in pkexec pacman snapper; do
    for dir in /usr/local/sbin /usr/local/bin /usr/sbin /usr/bin \
               /sbin /bin; do
        if [ -x "$dir/$tool" ]; then
            echo "SKIP: real trusted $tool at $dir/$tool"
            exit 0
        fi
    done
done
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
        "$here/update-snapshot-status-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/update-snapshot-status-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/update-snapshot-status-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/update-snapshot-status-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/etc" "$work/markers"
# Fake pkexec: auth failure is steered, success execs the tool
# exactly like the real one would after authorisation.
cat > "$work/bin/pkexec" <<EOF
#!/bin/sh
code=\$(cat "$work/markers/pkexec-exit" 2>/dev/null || echo 0)
if [ "\$code" != "0" ]; then
    echo "Not authorized" >&2
    exit "\$code"
fi
exec "\$@"
EOF
cat > "$work/bin/snapper" <<EOF
#!/bin/sh
touch "$work/markers/snapper-ran"
code=\$(cat "$work/markers/snapper-exit" 2>/dev/null || echo 0)
[ "\$code" = "0" ] || echo "snapper: creating snapshot failed" >&2
exit "\$code"
EOF
cat > "$work/bin/pacman" <<EOF
#!/bin/sh
touch "$work/markers/pacman-ran"
printf %s "\${LC_ALL-}" > "$work/markers/pacman-lc"
code=\$(cat "$work/markers/pacman-exit" 2>/dev/null || echo 0)
cat "$work/markers/pacman-out" 2>/dev/null || true
cat "$work/markers/pacman-err" >&2 2>/dev/null || true
[ "\$code" = "0" ] || echo "error: failed to commit transaction" >&2
exit "\$code"
EOF
chmod +x "$work/bin"/*
printf '/dev/sda2 /.snapshots btrfs rw 0 0\n' > "$work/markers/mounts"
PATH="$work/bin:/usr/bin:/bin" HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    GLASS_SETTINGS_PROC_MOUNTS="$work/markers/mounts" \
    GLASS_SETTINGS_TEST_HARNESS=1 \
    SNAPSHOT_TEST_MARKERS="$work/markers" \
    QT_QPA_PLATFORM=offscreen "$work/update-snapshot-status-test"
