#!/bin/sh
# Build + run the trusted-tools harness (batch22 P1-3): fake
# nmcli/checkupdates/pacman/fakeroot in a temp dir at the front
# of PATH must never run without GLASS_SETTINGS_TEST_HARNESS=1
# (the harness toggles it), and must work with it. Skips when a
# real trusted nmcli/checkupdates/pacman exists, since phase 1
# would then legitimately use the system tool. Needs Qt6
# Core/Gui/Qml/Quick dev files and moc.
set -eu
for tool in nmcli checkupdates pacman; do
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
        "$here/trusted-tools-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/trusted-tools-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/trusted-tools-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/trusted-tools-test"
fi
mkdir -p "$work/bin" "$work/home" "$work/etc" "$work/markers"
cat > "$work/bin/nmcli" <<EOF
#!/bin/sh
touch "$work/markers/nmcli-ran"
case " \$* " in
  *" radio "*) echo enabled ;;
  *" list "*) printf '*:TestNet:80:WPA2\n' ;;
  *" connect "*) cat > "$work/markers/nmcli-secret"; echo ok ;;
esac
exit 0
EOF
cat > "$work/bin/checkupdates" <<EOF
#!/bin/sh
touch "$work/markers/checkupdates-ran"
if [ -e "$work/markers/update-tools-error" ]; then
  echo "error: failed to synchronize all databases" >&2; exit 1
fi
if [ -e "$work/markers/checkupdates-none" ]; then exit 2; fi
echo "linux 6.1.1 -> 6.2.1"
exit 0
EOF
cat > "$work/bin/pacman" <<EOF
#!/bin/sh
touch "$work/markers/pacman-ran"
if [ -e "$work/markers/update-tools-error" ]; then
  echo "error: database file for 'core' does not exist" >&2; exit 1
fi
echo "linux 6.1.1 -> 6.2.1"
exit 0
EOF
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
touch "$work/markers/systemctl-ran"
exit 0
EOF
printf '#!/bin/sh\nexit 0\n' > "$work/bin/fakeroot"
chmod +x "$work/bin"/*
PATH="$work/bin:/usr/bin:/bin" HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    TRUSTED_TEST_MARKERS="$work/markers" \
    QT_QPA_PLATFORM=offscreen "$work/trusted-tools-test"
