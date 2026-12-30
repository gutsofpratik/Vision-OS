#!/bin/sh
# Build + run the AirPlay receiver backend harness. Needs Qt6
# Core/Gui/Qml/Quick dev files (pkg-config) and moc. TMPDIR is
# honoured so a full /tmp can be routed elsewhere. systemctl is
# a stateful stub (enable/disable/is-enabled over a flag file,
# calls logged); uxplay is a stub binary the harness removes
# and restores to prove the not-installed failure. PATH is
# restricted to the stub dir plus system dirs WITHOUT uxplay
# first, so a real uxplay cannot mask the absent case: the
# stub dir is first, and the harness deletes the stub — if a
# real uxplay exists later in PATH that one check would see
# it; on the dev sandbox there is none.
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
    "$here/airplay-test.cpp" "$app/src/personalinputbackend.cpp" \
    "$work/moc_personalinputbackend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
    -o "$work/airplay-test"
mkdir -p "$work/bin" "$work/home"
cat > "$work/bin/systemctl" <<EOF
#!/bin/sh
echo "\$@" >> "$work/systemctl.log"
# args: --user <verb> [--now] [unit]
# Stateful enabled/active flags; failure flags the harness
# plants: fail-restart, fail-reload, keep-active (disable
# succeeds but the receiver keeps running), no-active
# (enable succeeds but the receiver never stays up).
verb=\$2
case "\$verb" in
  is-enabled)
    if [ -f "$work/airplay-enabled" ]; then echo enabled; exit 0
    else echo disabled; exit 1; fi ;;
  is-active)
    if [ -f "$work/airplay-active" ]; then echo active; exit 0
    else echo inactive; exit 3; fi ;;
  enable) touch "$work/airplay-enabled"
    [ -f "$work/no-active" ] || touch "$work/airplay-active" ;;
  disable) rm -f "$work/airplay-enabled"
    [ -f "$work/keep-active" ] || rm -f "$work/airplay-active" ;;
  restart)
    if [ -f "$work/fail-restart" ]; then echo boom >&2; exit 1; fi
    touch "$work/airplay-active" ;;
  daemon-reload)
    if [ -f "$work/fail-reload" ]; then echo boom >&2; exit 1; fi ;;
esac
exit 0
EOF
cat > "$work/bin/uxplay" <<'EOF'
#!/bin/sh
exit 0
EOF
chmod +x "$work/bin/systemctl" "$work/bin/uxplay"
GLASS_SETTINGS_TEST_HARNESS=1 PATH="$work/bin:/usr/bin:/bin" HOME="$work/home" \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    AIRPLAY_TEST_SYSTEMCTL_LOG="$work/systemctl.log" \
    AIRPLAY_TEST_UXPLAY_STUB="$work/bin/uxplay" \
    AIRPLAY_TEST_WORK="$work" \
    QT_QPA_PLATFORM=offscreen "$work/airplay-test"
