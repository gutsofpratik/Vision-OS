#!/usr/bin/env bash
# Logic test for glass-alarmd. Usage:
#   run-logic-test.sh <glass-alarmd> <fake-notifications>
# Scenarios, each in a temp HOME with a private session bus:
#  1. watcher reschedule + on-time fire (Notify delivered, one-time alarm
#     self-disables) + notification Snooze action writes snooze.json +
#     snooze fire.
#  2. missed alarm 3 min late (daemon was down) fires late, labelled.
#  3. missed alarm 2 h late is recorded as missed, does NOT fire.
#  4. no session bus: fire is logged, delivery failure logged honestly.
#  5. RTC wake programmed (fake wakealarm + fake systemd-run) and the
#     selected bundled tone rings at the set volume, repeats, and stops
#     on Dismiss.
#  6. RTC no-stomp: a later foreign wakealarm is left untouched and the
#     failure is recorded honestly; wakeFromSuspend=false clears ours.
#  7. missed-old raises a "Missed alarm" notification; clearing it
#     (tombstone, as Clock does) is not resurrected on restart.
#  8. persisted countdown timer rings in the background (dismiss-
#     only notification, once across restart); a stale timer and a
#     paused timer do not ring.
# Alarm times are HH:mm (shared format), so scenario 1 waits for the
# next minute boundary (<= ~70 s).
set -u
DAEMON=$(readlink -f "$1"); FAKE=$(readlink -f "$2")
SCRIPT_DIR=$(dirname "$(readlink -f "$0")")
WORK=$(mktemp -d /tmp/glass-alarmd-test.XXXXXX)
# Sound-dir override is harness+temp only (batch521): copy tones.
SOUNDS="$WORK/sounds"; mkdir -p "$SOUNDS"
cp "$SCRIPT_DIR"/../../sounds/*.wav "$SOUNDS/"
# Never touch the real RTC / user manager / player from tests: fake
# wakealarm file, helper routes off unless a scenario overrides them,
# and a short ring cap in case bundled tones are installed system-wide.
echo 0 > "$WORK/wakealarm-default"
export GLASS_ALARMD_WAKEALARM="$WORK/wakealarm-default"
export GLASS_ALARMD_SYSTEMD_RUN=off GLASS_ALARMD_SYSTEMCTL=off
export GLASS_ALARMD_RTCWAKE=off GLASS_ALARMD_RING_SECONDS=2
export GLASS_ALARMD_RTC=off # scenarios 5/6 opt back in
# Fake paplay/systemd-run/systemctl in $WORK (temp) run only
# under the explicit harness opt-in (batch53 trusted tools).
export GLASS_CLOCK_TEST_HARNESS=1
PIDS=()
cleanup() { kill "${PIDS[@]}" 2>/dev/null; }
trap cleanup EXIT
fail() { echo "FAIL: $1"; echo "--- logs in $WORK"; exit 1; }
wait_grep() { # file pattern timeout_s label
    local i=0
    while [ "$i" -lt "$3" ]; do
        grep -q "$2" "$1" 2>/dev/null && return 0
        sleep 1; i=$((i+1))
    done
    fail "$4 (pattern '$2' not in $1)"; }
start_bus() { # echoes address; sets BUS_PID via file
    dbus-daemon --session --fork --print-address=1 --print-pid=1 > "$WORK/bus.txt"
    PIDS+=($(sed -n 2p "$WORK/bus.txt"))
    sed -n 1p "$WORK/bus.txt"; }
mkhome() { mkdir -p "$WORK/$1/.local/share/GlassOS/glass-clock"; echo "$WORK/$1"; }
datadir() { echo "$WORK/$1/.local/share/GlassOS/glass-clock"; }

echo "== scenario 1: watcher + fire + snooze (temp HOME, private bus) =="
H=$(mkhome s1); D=$(datadir s1)
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR FAKE_NOTIFICATIONS_SNOOZE=1 \
    "$FAKE" > "$WORK/s1-fake.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s1-fake.log" "ready" 10 "fake notifications ready"
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR \
    "$DAEMON" > "$WORK/s1-daemon.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s1-daemon.log" "nothing upcoming" 10 "daemon starts empty"
# Alarm at the next minute boundary at least 12 s away, one-time.
python3 - "$D" <<'PY'
import json, sys, datetime
now = datetime.datetime.now()
target = now.replace(second=0, microsecond=0) + datetime.timedelta(minutes=1)
if (target - now).total_seconds() < 12:
    target += datetime.timedelta(minutes=1)
alarm = {"id": "test-1", "time": target.strftime("%H:%M"), "label": "Logic test",
         "enabled": True, "days": "never",
         "armedAt": now.astimezone().isoformat()}
json.dump([alarm], open(sys.argv[1] + "/alarms.json", "w"))
print("alarm set for", target)
PY
wait_grep "$WORK/s1-daemon.log" "next Logic test at" 10 "watcher reschedules"
wait_grep "$WORK/s1-fake.log" 'Notify .*summary="Logic test"' 90 "notification delivered"
wait_grep "$WORK/s1-daemon.log" "notification delivered" 10 "daemon logs delivery"
wait_grep "$WORK/s1-daemon.log" "one-time alarm test-1 disabled" 10 "one-time self-disable"
grep -q '"enabled": false' "$D/alarms.json" || fail "alarms.json enabled=false after fire"
wait_grep "$WORK/s1-daemon.log" "snoozed until" 10 "snooze action handled"
[ -f "$D/snooze.json" ] || fail "snooze.json written"
# Pull the snooze forward to +3 s; watcher must reschedule and fire it.
python3 - "$D" <<'PY'
import json, sys, datetime
p = sys.argv[1] + "/snooze.json"
s = json.load(open(p))
s["fireAt"] = (datetime.datetime.now().astimezone()
               + datetime.timedelta(seconds=3)).isoformat()
json.dump(s, open(p, "w"))
PY
wait_grep "$WORK/s1-fake.log" 'summary="Logic test (snoozed)"' 15 "snooze fires"
echo "scenario 1 PASS"

echo "== scenario 2: missed 3 min late fires late =="
H=$(mkhome s2); D=$(datadir s2)
python3 - "$D" <<'PY'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
alarm = {"id": "test-2", "time": (now - datetime.timedelta(minutes=3)).strftime("%H:%M"),
         "label": "Missed recent", "enabled": True, "days": "",
         "armedAt": (now - datetime.timedelta(hours=1)).isoformat()}
json.dump([alarm], open(sys.argv[1] + "/alarms.json", "w"))
json.dump({"lastRun": (now - datetime.timedelta(minutes=10)).isoformat(),
           "fired": [], "missed": []},
          open(sys.argv[1] + "/alarmd-state.json", "w"))
PY
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR "$FAKE" > "$WORK/s2-fake.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s2-fake.log" "ready" 10 "fake notifications ready"
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 8 "$DAEMON" > "$WORK/s2-daemon.log" 2>&1
wait_grep "$WORK/s2-fake.log" 'summary="Missed recent" body=".*missed alarm"' 5 "missed fires labelled"
echo "scenario 2 PASS"

echo "== scenario 3: missed 2 h late recorded, not fired =="
H=$(mkhome s3); D=$(datadir s3)
python3 - "$D" <<'PY'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
alarm = {"id": "test-3", "time": (now - datetime.timedelta(hours=2)).strftime("%H:%M"),
         "label": "Missed old", "enabled": True, "days": "",
         "armedAt": (now - datetime.timedelta(hours=3)).isoformat()}
json.dump([alarm], open(sys.argv[1] + "/alarms.json", "w"))
json.dump({"lastRun": (now - datetime.timedelta(hours=3)).isoformat(),
           "fired": [], "missed": []},
          open(sys.argv[1] + "/alarmd-state.json", "w"))
PY
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR "$FAKE" > "$WORK/s3-fake.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s3-fake.log" "ready" 10 "fake notifications ready"
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 6 "$DAEMON" > "$WORK/s3-daemon.log" 2>&1
wait_grep "$WORK/s3-daemon.log" "missed alarm recorded" 5 "old miss recorded"
grep -q 'summary="Missed old"' "$WORK/s3-fake.log" \
    && fail "old missed alarm must not ring"
grep -q 'summary="Missed alarm: Missed old"' "$WORK/s3-fake.log" \
    || fail "old missed alarm raises a missed notification"
grep -q "Missed old" "$D/alarmd-state.json" || fail "missed entry in state file"
echo "scenario 3 PASS"

echo "== scenario 4: no session bus, honest log =="
H=$(mkhome s4); D=$(datadir s4)
cp "$(datadir s2)/alarms.json" "$D/alarms.json"
python3 - "$D" <<'PY'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
json.dump({"lastRun": (now - datetime.timedelta(minutes=10)).isoformat(),
           "fired": [], "missed": []},
          open(sys.argv[1] + "/alarmd-state.json", "w"))
# Deterministic sound line: tone=none is silent on every host,
# unlike the old no-op assumption (a host with a trusted player
# + freedesktop fallback sound rings for real, batch53).
json.dump([{"alarmSound": "none"}], open(sys.argv[1] + "/settings.json", "w"))
PY
HOME=$H env -u DBUS_SESSION_BUS_ADDRESS timeout 6 "$DAEMON" > "$WORK/s4-daemon.log" 2>&1
wait_grep "$WORK/s4-daemon.log" "FIRE test-2" 5 "fires without bus"
wait_grep "$WORK/s4-daemon.log" "notification NOT delivered: no session bus" 5 "honest no-bus log"
wait_grep "$WORK/s4-daemon.log" "sound: silent (tone=none)" 5 "honest silent-tone log"
echo "scenario 4 PASS"
echo "== scenario 5: RTC wake + sound selection/volume/repeat/dismiss =="
H=$(mkhome s5); D=$(datadir s5)
mkdir -p "$WORK/fakebin"
cat > "$WORK/fakebin/paplay" <<'EOS'
#!/bin/sh
echo "paplay $@" >> "$FAKE_PLAYER_LOG"
sleep 0.3
EOS
cat > "$WORK/fakebin/systemd-run" <<'EOS'
#!/bin/sh
echo "systemd-run $@" >> "$FAKE_SYSTEMD_LOG"
exit 0
EOS
cat > "$WORK/fakebin/systemctl" <<'EOS'
#!/bin/sh
echo "systemctl $@" >> "$FAKE_SYSTEMD_LOG"
exit 0
EOS
chmod +x "$WORK/fakebin/"*
echo 0 > "$WORK/wakealarm5"
python3 - "$D" "$WORK" <<'PYEOF'
import json, sys, datetime
d, work = sys.argv[1], sys.argv[2]
now = datetime.datetime.now().astimezone()
future = (now + datetime.timedelta(minutes=3)).replace(second=0, microsecond=0)
alarms = [
  {"id": "test-5a", "time": (now - datetime.timedelta(minutes=3)).strftime("%H:%M"),
   "label": "Ring now", "enabled": True, "days": "",
   "armedAt": (now - datetime.timedelta(hours=1)).isoformat()},
  {"id": "test-5b", "time": future.strftime("%H:%M"),
   "label": "Wake later", "enabled": True, "days": "",
   "armedAt": now.isoformat()}]
json.dump(alarms, open(d + "/alarms.json", "w"))
json.dump({"lastRun": (now - datetime.timedelta(minutes=10)).isoformat(),
           "fired": [], "missed": []}, open(d + "/alarmd-state.json", "w"))
json.dump([{"alarmSound": "glass-chime", "alarmVolume": 50,
            "wakeFromSuspend": True}], open(d + "/settings.json", "w"))
# Expected wake epoch: next alarm minus 60 s.
open(work + "/expected-wake.txt", "w").write(
    str(int((future - datetime.timedelta(seconds=60)).timestamp())))
PYEOF
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR FAKE_NOTIFICATIONS_DISMISS=1 \
    "$FAKE" > "$WORK/s5-fake.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s5-fake.log" "ready" 10 "fake notifications ready"
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR \
    PATH="$WORK/fakebin:$PATH" \
    FAKE_PLAYER_LOG="$WORK/s5-player.log" FAKE_SYSTEMD_LOG="$WORK/s5-systemd.log" \
    GLASS_ALARM_SOUND_DIR="$SOUNDS" GLASS_ALARMD_RING_SECONDS=30 \
    GLASS_ALARMD_RTC=on \
    GLASS_ALARMD_WAKEALARM="$WORK/wakealarm5" \
    GLASS_ALARMD_SYSTEMD_RUN="$WORK/fakebin/systemd-run" \
    GLASS_ALARMD_SYSTEMCTL="$WORK/fakebin/systemctl" \
    "$DAEMON" > "$WORK/s5-daemon.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s5-daemon.log" "rtc: wake programmed" 10 "RTC wake programmed"
[ "$(cat "$WORK/wakealarm5")" = "$(cat "$WORK/expected-wake.txt")" ] \
    || fail "wakealarm epoch $(cat "$WORK/wakealarm5") != expected $(cat "$WORK/expected-wake.txt")"
wait_grep "$WORK/s5-systemd.log" "WakeSystem=true" 5 "systemd timer WakeSystem"
wait_grep "$WORK/s5-player.log" "glass-chime.wav" 10 "selected tone plays"
grep -q -- "--volume=32768" "$WORK/s5-player.log" \
    || fail "volume 50 applied as paplay --volume=32768"
wait_grep "$WORK/s5-daemon.log" "ringing stopped (dismissed)" 10 "dismiss stops ring"
COUNT1=$(grep -c paplay "$WORK/s5-player.log")
[ "$COUNT1" -ge 2 ] || fail "tone repeated before dismiss (count=$COUNT1)"
sleep 2
COUNT2=$(grep -c paplay "$WORK/s5-player.log")
[ "$COUNT1" = "$COUNT2" ] || fail "ringing continued after dismiss ($COUNT1 -> $COUNT2)"
grep -q '"programmed": true' "$D/alarmd-state.json" || fail "rtc state programmed"
echo "scenario 5 PASS"

echo "== scenario 6: RTC no-stomp + wake off clears ours =="
H=$(mkhome s6); D=$(datadir s6)
python3 - "$D" "$WORK" <<'PYEOF'
import json, sys, datetime
d, work = sys.argv[1], sys.argv[2]
now = datetime.datetime.now().astimezone()
future = (now + datetime.timedelta(minutes=3)).replace(second=0, microsecond=0)
json.dump([{"id": "test-6", "time": future.strftime("%H:%M"), "label": "Later",
            "enabled": True, "days": "", "armedAt": now.isoformat()}],
          open(d + "/alarms.json", "w"))
foreign = int((now + datetime.timedelta(hours=2)).timestamp())
open(work + "/wakealarm6", "w").write(str(foreign))
open(work + "/foreign-wake.txt", "w").write(str(foreign))
PYEOF
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR GLASS_ALARMD_RTC=on \
    GLASS_ALARMD_WAKEALARM="$WORK/wakealarm6" \
    timeout 6 "$DAEMON" > "$WORK/s6-daemon.log" 2>&1
wait_grep "$WORK/s6-daemon.log" "not stomping" 5 "foreign wakealarm not stomped"
[ "$(cat "$WORK/wakealarm6")" = "$(cat "$WORK/foreign-wake.txt")" ] \
    || fail "foreign wakealarm changed"
grep -q '"programmed": false' "$D/alarmd-state.json" || fail "rtc failure recorded"
# Now: our wakealarm on file + wakeFromSuspend=false -> cleared to 0.
python3 - "$D" "$WORK" <<'PYEOF'
import json, sys, datetime
d, work = sys.argv[1], sys.argv[2]
now = datetime.datetime.now().astimezone()
ours = int((now + datetime.timedelta(minutes=2)).timestamp())
open(work + "/wakealarm6", "w").write(str(ours))
state = json.load(open(d + "/alarmd-state.json"))
state["rtc"] = {"programmed": True, "wakealarmEpoch": ours}
json.dump(state, open(d + "/alarmd-state.json", "w"))
json.dump([{"wakeFromSuspend": False}], open(d + "/settings.json", "w"))
PYEOF
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR GLASS_ALARMD_RTC=on \
    GLASS_ALARMD_WAKEALARM="$WORK/wakealarm6" \
    timeout 6 "$DAEMON" > "$WORK/s6b-daemon.log" 2>&1
wait_grep "$WORK/s6b-daemon.log" "cleared our wakealarm" 5 "wake off clears ours"
[ "$(cat "$WORK/wakealarm6")" = "0" ] || fail "wakealarm cleared to 0"
echo "scenario 6 PASS"

echo "== scenario 7: missed notification + clear tombstone =="
H=$(mkhome s7); D=$(datadir s7)
cp "$(datadir s3)/alarms.json" "$D/alarms.json"
python3 - "$D" <<'PYEOF'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
json.dump({"lastRun": (now - datetime.timedelta(hours=3)).isoformat(),
           "fired": [], "missed": []},
          open(sys.argv[1] + "/alarmd-state.json", "w"))
PYEOF
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR "$FAKE" > "$WORK/s7-fake.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s7-fake.log" "ready" 10 "fake notifications ready"
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 6 "$DAEMON" > "$WORK/s7-daemon.log" 2>&1
wait_grep "$WORK/s7-fake.log" 'summary="Missed alarm: Missed old"' 5 "missed notification"
grep -q 'actions=dismiss,Dismiss' "$WORK/s7-fake.log" \
    || fail "missed notification is dismiss-only (no snooze)"
# Simulate Clock's Clear: tombstone keys, empty missed, restart daemon.
python3 - "$D" <<'PYEOF'
import json, sys
p = sys.argv[1] + "/alarmd-state.json"
state = json.load(open(p))
state["missedDismissed"] = [m["key"] for m in state["missed"]]
state["missed"] = []
json.dump(state, open(p, "w"))
PYEOF
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 6 "$DAEMON" > "$WORK/s7b-daemon.log" 2>&1
python3 - "$D" <<'PYEOF'
import json, sys
state = json.load(open(sys.argv[1] + "/alarmd-state.json"))
assert state["missed"] == [], f"missed resurrected: {state['missed']}"
assert state["missedDismissed"], "tombstone lost"
print("tombstone held")
PYEOF
echo "scenario 7 PASS"
echo "== scenario 8: background timer ringing =="
H=$(mkhome s8); D=$(datadir s8)
python3 - "$D" <<'PYEOF'
import json, sys, time
end_ms = int((time.time() + 3) * 1000)
json.dump([{"timerSound": "none",
            "timer": {"running": True, "finished": False,
                      "totalSeconds": 60, "remainingMs": 3000,
                      "endAtMs": end_ms, "label": "Tea"}}],
          open(sys.argv[1] + "/settings.json", "w"))
PYEOF
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR "$FAKE" > "$WORK/s8-fake.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s8-fake.log" "ready" 10 "fake notifications ready"
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR "$DAEMON" > "$WORK/s8-daemon.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s8-daemon.log" "next timer: Tea at" 10 "timer scheduled"
wait_grep "$WORK/s8-daemon.log" "FIRE timer" 10 "timer fires in background"
wait_grep "$WORK/s8-fake.log" 'summary="Timer finished' 5 "timer notification"
grep -q 'actions=dismiss,Dismiss' "$WORK/s8-fake.log" \
    || fail "timer notification is dismiss-only (no snooze)"
# Restart with the same (still "running", now past) timer record:
# the fired ledger means it never rings twice.
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 5 "$DAEMON" > "$WORK/s8b-daemon.log" 2>&1
grep -q "FIRE timer" "$WORK/s8b-daemon.log" && fail "timer refired on restart"
# Stale timer (ended 2 h ago): logged, not rung. Paused: silent.
python3 - "$D" <<'PYEOF'
import json, sys, time
end_ms = int((time.time() - 7200) * 1000)
json.dump([{"timerSound": "none",
            "timer": {"running": True, "finished": False,
                      "totalSeconds": 60, "remainingMs": 0,
                      "endAtMs": end_ms, "label": "Stale"}}],
          open(sys.argv[1] + "/settings.json", "w"))
PYEOF
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 5 "$DAEMON" > "$WORK/s8c-daemon.log" 2>&1
wait_grep "$WORK/s8c-daemon.log" "not rung" 5 "stale timer not rung"
grep -q "FIRE timer" "$WORK/s8c-daemon.log" && fail "stale timer rang"
python3 - "$D" <<'PYEOF'
import json, sys, time
end_ms = int((time.time() - 60) * 1000)
json.dump([{"timerSound": "none",
            "timer": {"running": False, "finished": False,
                      "totalSeconds": 60, "remainingMs": 30000,
                      "endAtMs": end_ms, "label": "Paused"}}],
          open(sys.argv[1] + "/settings.json", "w"))
PYEOF
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 5 "$DAEMON" > "$WORK/s8d-daemon.log" 2>&1
grep -q "FIRE timer" "$WORK/s8d-daemon.log" && fail "paused timer rang"
echo "scenario 8 PASS"
echo "== scenario 9: crashing player rings once, logged, no repeat =="
H=$(mkhome s9); D=$(datadir s9)
mkdir -p "$WORK/fakebin9"
cat > "$WORK/fakebin9/paplay" <<'EOS'
#!/bin/sh
echo "paplay $@" >> "$FAKE_PLAYER_LOG"
kill -SEGV $$
EOS
chmod +x "$WORK/fakebin9/paplay"
cp "$(datadir s2)/alarms.json" "$D/alarms.json"
python3 - "$D" <<'PYEOF'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
json.dump({"lastRun": (now - datetime.timedelta(minutes=10)).isoformat(),
           "fired": [], "missed": []},
          open(sys.argv[1] + "/alarmd-state.json", "w"))
json.dump([{"alarmSound": "glass-chime", "alarmVolume": 50}],
          open(sys.argv[1] + "/settings.json", "w"))
PYEOF
ADDR=$(start_bus)
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR \
    PATH="$WORK/fakebin9:$PATH" \
    FAKE_PLAYER_LOG="$WORK/s9-player.log" \
    GLASS_ALARM_SOUND_DIR="$SOUNDS" GLASS_ALARMD_RING_SECONDS=30 \
    timeout 8 "$DAEMON" > "$WORK/s9-daemon.log" 2>&1
wait_grep "$WORK/s9-daemon.log" "sound: player crashed, not repeating" 5 "crash logged honestly"
COUNT=$(grep -c paplay "$WORK/s9-player.log")
[ "$COUNT" = "1" ] || fail "crashing player repeated (count=$COUNT)"
echo "scenario 9 PASS"
echo "ALL PASS (logs: $WORK)"
