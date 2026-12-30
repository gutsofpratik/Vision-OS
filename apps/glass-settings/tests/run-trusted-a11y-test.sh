#!/bin/sh
# Build + run the trusted-a11y harness (security batch54):
# orca/spd-say/xdg-open/whisper-cli/notify-send/eviacam/
# glass-help shadows (non-temp dir, like ~/.local/bin) must
# never run or be baked into autostart/units/scripts, with or
# without GLASS_SETTINGS_TEST_HARNESS=1; canonical temp fakes
# run only with the opt-in, scrubbed env. Skips when a real
# trusted orca/spd-say/whisper-cli/notify-send/eviacam/
# glass-help exists (phase 1 would legitimately use it).
# Needs Qt6 Core/Gui/Qml/Quick dev files and moc.
set -eu
for tool in orca spd-say espeak-ng espeak whisper-cli \
            notify-send eviacam glass-help; do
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
# Non-temp shadow (canonical path outside /tmp|/var/tmp|/dev/shm),
# like a ~/.local/bin plant.
shadow=$(mktemp -d "$HOME/.vision-sec54-shadow.XXXXXX")
trap 'rm -rf "$work" "$shadow"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
[ -x "$moc" ] || moc=/usr/lib/x86_64-linux-gnu/qt6/libexec/moc
"$moc" "$app/src/settingsbackend.h" \
    -o "$work/moc_settingsbackend.cpp"
"$moc" "$app/src/personalinputbackend.h" \
    -o "$work/moc_personalinputbackend.cpp"
if pkg-config --exists Qt6Core Qt6Gui Qt6Qml Qt6Quick 2>/dev/null; then
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        "$here/trusted-a11y-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/trusted-a11y-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
        -I"$qtinc" -I"$qtinc/QtCore" -I"$qtinc/QtGui" \
        -I"$qtinc/QtQml" -I"$qtinc/QtQuick" \
        "$here/trusted-a11y-test.cpp" \
        "$app/src/settingsbackend.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_settingsbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/trusted-a11y-test"
fi
mkdir -p "$work/bin" "$work/linkbin" "$work/home/.local/share/whisper" \
    "$work/markers" "$work/etc" "$work/sys" "$work/dev" \
    "$work/proc" "$work/var"
echo x > "$work/home/.local/share/whisper/ggml-tiny.bin"
touch "$work/dev/video0"
for dir in "$shadow" "$work/bin"; do
    for exe in orca spd-say espeak-ng espeak xdg-open whisper-cli \
               notify-send eviacam glass-help parec pactl; do
        cat > "$dir/$exe" <<EOF
#!/bin/sh
touch "$work/markers/$exe.ran"
printf '%s\n' "\$*" > "$work/markers/$exe.args"
env > "$work/markers/$exe.env"
exit 0
EOF
    done
    chmod +x "$dir"/*
done
# Stateful systemctl stub (temp bin only): captions enable flow.
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
verb=\$2
unit=""
for a in "\$@"; do unit=\$a; done
case "\$verb" in
  is-active)
    if [ -f "$work/enabled-\$unit" ]; then echo active; exit 0
    else echo inactive; exit 3; fi ;;
  is-enabled)
    if [ -f "$work/enabled-\$unit" ]; then echo enabled; exit 0
    else echo disabled; exit 1; fi ;;
  enable) touch "$work/enabled-\$unit" ;;
  disable) rm -f "$work/enabled-\$unit" ;;
esac
exit 0
EOF
chmod +x "$work/bin/systemctl"
ln -s "$shadow/eviacam" "$work/linkbin/eviacam"
PATH="$shadow:/usr/bin:/bin" HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_TEST_HARNESS=1 \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    GLASS_SETTINGS_SYS_ROOT="$work/sys" \
    GLASS_SETTINGS_DEV_ROOT="$work/dev" \
    GLASS_SETTINGS_PROC_ROOT="$work/proc" \
    GLASS_SETTINGS_VAR_ROOT="$work/var" \
    A11Y_SHADOW_BIN="$shadow" A11Y_TEMP_BIN="$work/bin" \
    A11Y_LINK_BIN="$work/linkbin" A11Y_MARKERS="$work/markers" \
    LD_PRELOAD=/evil.so BASH_ENV=/evil.sh \
    GLASS_SESSION_MARK=kept \
    QT_QPA_PLATFORM=offscreen "$work/trusted-a11y-test"
