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
mkdir -p "$work/bin" "$work/home" "$work/etc" "$work/markers" \
    "$work/markers/enabled" "$work/markers/active"
cat > "$work/bin/nmcli" <<EOF
#!/bin/sh
touch "$work/markers/nmcli-ran"
case " \$* " in
  *" connection show uuid "*) echo 'endpoint=203.0.113.10:51820' ;;
  *" connection show "*) printf 'TestVPN:uuid-1:wireguard\n' ;;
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
# Stateful per-unit stub (batch74): enable/disable track
# is-enabled; unit-start-dies leaves an enabled unit inactive,
# unit-stop-ignored leaves a disabled unit active.
touch "$work/markers/systemctl-ran"
printf '%s|%s' "\$XDG_RUNTIME_DIR" "\$DBUS_SESSION_BUS_ADDRESS" > "$work/markers/systemctl-env"
verb=""; unit=""
for a in "\$@"; do case "\$a" in --user|--now|--quiet) ;; *)
  if [ -z "\$verb" ]; then verb=\$a; else unit=\$a; fi ;;
esac; done
case "\$verb" in
  is-enabled)
    if [ -f "$work/markers/enabled/\$unit" ]; then
      echo enabled; exit 0
    else echo disabled; exit 1; fi ;;
  is-active)
    if [ -f "$work/markers/active/\$unit" ]; then
      echo active; exit 0
    else echo inactive; exit 3; fi ;;
  enable)
    touch "$work/markers/enabled/\$unit"
    [ -e "$work/markers/unit-start-dies" ] || \
      touch "$work/markers/active/\$unit" ;;
  disable)
    rm -f "$work/markers/enabled/\$unit"
    [ -e "$work/markers/unit-stop-ignored" ] || \
      rm -f "$work/markers/active/\$unit" ;;
  restart|start)
    if [ -e "$work/markers/unit-start-dies" ]; then
      rm -f "$work/markers/active/\$unit"
    else touch "$work/markers/active/\$unit"; fi ;;
  kill)
    # kill -s HUP <unit>: unit is the last argument. A logind
    # that dies on reload leaves the unit inactive.
    for a in "\$@"; do unit=\$a; done
    if [ -e "$work/markers/logind-dies" ]; then
      rm -f "$work/markers/active/\$unit"
    else touch "$work/markers/active/\$unit"; fi ;;
  reload)
    if [ -e "$work/markers/smb-reload-fails" ]; then
      echo "Failed to reload smb.service" >&2; exit 1
    fi
    touch "$work/markers/smb-reloaded" ;;
esac
exit 0
EOF
# readWired chain stubs (batch74): without these the real
# timedatectl waits on a missing system bus for seconds per
# setter and the wired-busy waits time out.
cat > "$work/bin/timedatectl" <<'EOF'
#!/bin/sh
case "$1" in
  show) printf 'NTP=yes\nNTPSynchronized=yes\nTimezone=UTC\n' ;;
  timesync-status) echo 'Server: stub' ;;
esac
exit 0
EOF
printf '#!/bin/sh\necho stub-sink\nexit 0\n' > "$work/bin/pactl"
printf '#!/bin/sh\necho media=A4\nexit 0\n' > "$work/bin/lpoptions"
printf '#!/bin/sh\nexit 0\n' > "$work/bin/fakeroot"
# batch75: installApps on requires a trusted flatpak to exist.
printf '#!/bin/sh\nexit 0\n' > "$work/bin/flatpak"
# batch76: system timers go through pkexec (fake execs the root
# shell); securityResponses on requires a trusted fwupdmgr.
cat > "$work/bin/pkexec" <<EOF
#!/bin/sh
printf '%s|%s' "\$XDG_RUNTIME_DIR" "\$DBUS_SESSION_BUS_ADDRESS" > "$work/markers/pkexec-env"
exec "\$@"
EOF
printf '#!/bin/sh\nexit 0\n' > "$work/bin/fwupdmgr"
# batch77: signed-auto-allow on requires firewall-cmd/ss;
# vpn kill switch on requires nft (nmcli stub above lists a
# wireguard profile with a literal endpoint).
cat > "$work/bin/firewall-cmd" <<EOF
#!/bin/sh
# Stateful default zone (batch79 firewall block-all).
case "\$1" in
  --get-default-zone)
    if [ -f "$work/markers/firewall-zone" ]; then
      cat "$work/markers/firewall-zone"
    else echo public; fi ;;
  --set-default-zone=*)
    printf %s "\${1#--set-default-zone=}" \
      > "$work/markers/firewall-zone" ;;
esac
exit 0
EOF
# batch79: backup timer on requires snapper; autotz on
# requires curl (timedatectl stub above).
printf '#!/bin/sh\nexit 0\n' > "$work/bin/snapper"
printf '#!/bin/sh\nexit 0\n' > "$work/bin/curl"
printf '#!/bin/sh\nexit 0\n' > "$work/bin/ss"
printf '#!/bin/sh\nexit 0\n' > "$work/bin/nft"
# batch78: guest shared folders settle re-reads testparm.
cat > "$work/bin/testparm" <<EOF
#!/bin/sh
# batch1071: guest-ok read-back too -- Yes only if the
# generated include blankets [global] with guest ok.
case "\$*" in
  *"guest ok"*)
    if grep -q 'guest ok = yes' \
        "$work/etc/samba/vision-guest.conf" 2>/dev/null;
    then echo 'Yes'; else echo 'No'; fi ;;
  *)
    if [ -f "$work/etc/samba/vision-guest.conf" ] && \
       grep -q 'vision-guest.conf' "$work/etc/samba/smb.conf" \
       2>/dev/null; then echo 'Bad User'; else echo 'Never'; fi ;;
esac
exit 0
EOF
# batch86: video-battery on requires trusted powerprofilesctl.
printf '#!/bin/sh\n[ "$1" = get ] && echo balanced\nexit 0\n' > "$work/bin/powerprofilesctl"
# batch89: downtime ON requires trusted notify-send/loginctl.
printf '#!/bin/sh\nexit 0\n' > "$work/bin/notify-send"
printf '#!/bin/sh\nexit 0\n' > "$work/bin/loginctl"
# batch93: video-on-battery on requires a trusted
# powerprofilesctl; pp-set-fails makes `set` fail so the
# restore path must surface it and keep the record.
cat > "$work/bin/powerprofilesctl" <<EOF
#!/bin/sh
case "\$1" in
  get) echo balanced ;;
  set) [ -e "$work/markers/pp-set-fails" ] && {
         echo "Failed to set profile" >&2; exit 1; } ;;
esac
exit 0
EOF
# batch101: deleted-backup watcher seed (snapper list +
# notify-send), marker-controlled failure.
cat > "$work/bin/snapper" <<EOF
#!/bin/sh
if [ -e "$work/markers/snapper-fail" ]; then
  echo "snapper: root config broken" >&2; exit 1
fi
printf 'root,1,2026\nroot,2,2026\n'
exit 0
EOF
# batch101+102: notify-send, marker-controlled failure,
# every notice logged.
cat > "$work/bin/notify-send" <<EOF
#!/bin/sh
if [ -e "$work/markers/notify-fail" ]; then
  echo "notify-send: no daemon" >&2; exit 1
fi
echo notice >> "$work/markers/notify-log"
exit 0
EOF
chmod +x "$work/bin"/*
PATH="$work/bin:/usr/bin:/bin" HOME="$work/home" USER=tester \
    XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    GLASS_SETTINGS_TEST_HARNESS=1 \
    GLASS_SETTINGS_ETC_ROOT="$work/etc" \
    TRUSTED_TEST_MARKERS="$work/markers" \
    QT_QPA_PLATFORM=offscreen "$work/trusted-tools-test"
