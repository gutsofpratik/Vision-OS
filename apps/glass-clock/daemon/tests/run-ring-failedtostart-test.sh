#!/bin/sh
# Ring-player FailedToStart harness for glass-alarmd: a player that
# vanishes / becomes unexecutable between soundPlayerCommand resolve
# and QProcess::start emits errorOccurred(FailedToStart) and NO
# finished(). The daemon must log the failure, clear its ring state
# (no fake ringing, no leaked QProcess) and ring normally once a
# working player is back. Needs Qt6 Core/DBus dev files and moc.
# Throwaway HOME, no session bus, RTC routes off.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
daemon=$(dirname -- "$here")
app=$(dirname -- "$daemon")
work=$(mktemp -d)
trap 'if [ -n "${DPID:-}" ]; then kill "$DPID" 2>/dev/null; fi; rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$daemon/main.cpp" -o "$work/main.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$work" \
    "$daemon/main.cpp" "$app/src/menubarstate.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus) \
    -o "$work/glass-alarmd"

mkdir -p "$work/sounds"; cp "$app"/sounds/*.wav "$work/sounds/"
home="$work/home"; data="$home/.local/share/GlassOS/glass-clock"
mkdir -p "$data" "$work/fakebin"
echo 0 > "$work/wakealarm"
# Unstartable fake paplay: harness opt-in resolves it, exec fails
# (bad interpreter) -- the same FailedToStart as a vanished player.
printf '#!/nonexistent/interpreter\n' > "$work/fakebin/paplay"
chmod +x "$work/fakebin/paplay"
python3 - "$data" <<'PY'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
alarm = {"id": "fts-1", "time": (now - datetime.timedelta(minutes=3)).strftime("%H:%M"),
         "label": "Broken player", "enabled": True, "days": "",
         "armedAt": (now - datetime.timedelta(hours=1)).isoformat()}
json.dump([alarm], open(sys.argv[1] + "/alarms.json", "w"))
json.dump({"lastRun": (now - datetime.timedelta(minutes=10)).isoformat(),
           "fired": [], "missed": []},
          open(sys.argv[1] + "/alarmd-state.json", "w"))
PY
HOME="$home" PATH="$work/fakebin:$PATH" GLASS_CLOCK_TEST_HARNESS=1 \
    GLASS_ALARM_SOUND_DIR="$work/sounds" GLASS_ALARMD_RING_SECONDS=30 \
    GLASS_ALARMD_RTC=off GLASS_ALARMD_WAKEALARM="$work/wakealarm" \
    GLASS_ALARMD_SYSTEMD_RUN=off GLASS_ALARMD_SYSTEMCTL=off \
    GLASS_ALARMD_RTCWAKE=off \
    "$work/glass-alarmd" > "$work/daemon.log" 2>&1 &
DPID=$!
wait_grep() { # pattern timeout_s label
    i=0
    while [ "$i" -lt "$2" ]; do
        grep -q "$1" "$work/daemon.log" 2>/dev/null && return 0
        sleep 1; i=$((i+1))
    done
    echo "FAIL: $3 (pattern '$1' not in daemon log)"; cat "$work/daemon.log"; exit 1
}
wait_grep 'FIRE fts-1' 10 "alarm fires"
wait_grep 'sound: ringing .* via paplay' 10 "ring attempted via resolved player"
wait_grep 'sound: player could not start' 10 "FailedToStart logged honestly, no fake ringing"
sleep 2
[ "$(grep -c 'sound: ringing' "$work/daemon.log")" = 1 ] \
    || { echo "FAIL: ring repeated/spun after FailedToStart"; cat "$work/daemon.log"; exit 1; }
echo "PASS unstartable player: failure logged once, no fake ringing/spin"

# Working player afterwards, same daemon: swap paplay, add a second
# due alarm; the watcher reload must fire it and ring for real.
cat > "$work/fakebin/paplay" <<EOS
#!/bin/sh
echo "paplay \$@" >> "$work/player.log"
sleep 0.2
EOS
chmod +x "$work/fakebin/paplay"
python3 - "$data" <<'PY'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
alarms = json.load(open(sys.argv[1] + "/alarms.json"))
alarms.append({"id": "fts-2",
               "time": (now - datetime.timedelta(minutes=4)).strftime("%H:%M"),
               "label": "Working player", "enabled": True, "days": "",
               "armedAt": (now - datetime.timedelta(hours=1)).isoformat()})
json.dump(alarms, open(sys.argv[1] + "/alarms.json", "w"))
PY
wait_grep 'FIRE fts-2' 15 "second alarm fires after player fixed"
i=0
while [ "$i" -lt 10 ]; do
    [ -f "$work/player.log" ] && [ "$(grep -c paplay "$work/player.log")" -ge 2 ] && break
    sleep 1; i=$((i+1))
done
[ -f "$work/player.log" ] && [ "$(grep -c paplay "$work/player.log")" -ge 2 ] \
    || { echo "FAIL: working player did not ring/repeat after failure"; cat "$work/daemon.log"; exit 1; }
echo "PASS working player afterwards rings and repeats"
kill "$DPID" 2>/dev/null; DPID=
echo "ALL PASS"
