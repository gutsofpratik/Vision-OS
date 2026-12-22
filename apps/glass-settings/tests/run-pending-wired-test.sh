#!/bin/sh
# Build + run the pending-reduction backend harness (live
# captions, head pointer, browser credit-card AutoFill, backup
# exclude-folders detection, diagnostics report timer, family
# location sharing, Contacts/Reminders/Notes account checks).
# Needs Qt6 Core/Gui/Qml/Quick dev files and moc. TMPDIR is
# honoured so a full /tmp can be routed elsewhere. systemctl
# is a stateful per-unit stub; whisper-cli/parec/pactl/
# notify-send/eviacam/vdirsyncer/secret-tool are stubs the
# harness removes to prove honest absent-tool failures (a real
# one later in PATH would mask that check; on the dev sandbox
# there are none). pkexec execs its arguments against the
# fixture var root; geoclue-where-am-i prints a fixed fix.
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
    g++ -std=c++20 -fPIC -I"$app/src" \
        "$here/pending-wired-test.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
        -o "$work/pending-wired-test"
else
    qtinc=/usr/include/x86_64-linux-gnu/qt6
    g++ -std=c++20 -fPIC -I"$app/src" -I"$qtinc" \
        -I"$qtinc/QtCore" -I"$qtinc/QtGui" -I"$qtinc/QtQml" \
        -I"$qtinc/QtQuick" \
        "$here/pending-wired-test.cpp" \
        "$app/src/personalinputbackend.cpp" \
        "$work/moc_personalinputbackend.cpp" \
        -lQt6Core -lQt6Gui -lQt6Qml -lQt6Quick \
        -o "$work/pending-wired-test"
fi
mkdir -p "$work/bin" "$work/home/Documents" "$work/enabled" \
    "$work/active" \
mkdir -p "$work/bin" "$work/home/Documents" "$work/enabled" "$work/active" \
    "$work/sys" "$work/etc" "$work/dev" "$work/proc" "$work/var"
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
# args: [--user] <verb> [--now] [unit]
# Stateful enabled+active (batch80 diagnostics on verifies
# is-active; enable --now leaves the unit active, disable
# --now leaves it inactive).
# Stateful enabled+active (batch81 backup-watch/warranty on
# verifies is-active; enable --now leaves the unit active,
# disable --now leaves it inactive).
verb=""; unit=""
for a in "\$@"; do case "\$a" in --user|--now) ;; *)
  if [ -z "\$verb" ]; then verb=\$a; else unit=\$a; fi ;;
esac; done
case "\$verb" in
  is-enabled)
    if [ -f "$work/enabled/\$unit" ]; then echo enabled; exit 0
    else echo disabled; exit 1; fi ;;
  enable) touch "$work/enabled/\$unit" "$work/active/\$unit" ;;
  disable) rm -f "$work/enabled/\$unit" "$work/active/\$unit" ;;
  is-active)
    if [ -f "$work/active/\$unit" ]; then echo active; exit 0
    else echo inactive; exit 3; fi ;;
esac
exit 0
EOF
# batch80: diagnostics script embeds the trusted journalctl;
# the stub keeps the first report deterministic.
printf '#!/bin/sh\necho stub journal errors\nexit 0\n' \
    > "$work/bin/journalctl"
cat > "$work/bin/pkexec" <<'EOF'
#!/bin/sh
exec "$@"
EOF
cat > "$work/bin/geoclue-where-am-i" <<'EOF'
#!/bin/sh
echo "Latitude: 18.52"
echo "Longitude: 73.86"
echo "Accuracy: 25.0 meters"
EOF
cat > "$work/bin/flatpak" <<'EOF'
#!/bin/sh
case "$1" in
  list) printf 'org.example.App\tExample App\t1.2\n' ;;
  remotes) printf 'flathub\thttps://dl.flathub.org/repo/\n' ;;
esac
exit 0
EOF
for exe in whisper-cli parec pactl notify-send eviacam \
           vdirsyncer secret-tool keyd spd-say kdeconnect-cli \
           busctl sleep; do
    printf '#!/bin/sh\nexit 0\n' > "$work/bin/$exe"
done
chmod +x "$work/bin"/*
cat > "$work/proc-input" <<'EOF'
I: Bus=0018 Vendor=1234 Product=5678 Version=0100
N: Name="Test Touchpad"
H: Handlers=mouse0 event5

I: Bus=0003 Vendor=046d Product=c52b Version=0111
N: Name="Test Mouse"
H: Handlers=mouse1 event6
EOF
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    XDG_DOCUMENTS_DIR="$work/home/Documents" \
    GLASS_SETTINGS_SYS_ROOT="$work/sys" \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    GLASS_SETTINGS_DEV_ROOT="$work/dev" \
    GLASS_SETTINGS_PROC_ROOT="$work/proc" \
    GLASS_SETTINGS_VAR_ROOT="$work/var" \
    GLASS_SETTINGS_PROC_INPUT="$work/proc-input" \
    PENDING_TEST_BIN="$work/bin" \
    QT_QPA_PLATFORM=offscreen "$work/pending-wired-test"
