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
# Alarm times are HH:mm (shared format), so scenario 1 waits for the
# next minute boundary (<= ~70 s).
set -u
DAEMON=$(readlink -f "$1"); FAKE=$(readlink -f "$2")
WORK=$(mktemp -d /tmp/glass-alarmd-test.XXXXXX)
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
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR \
    "$DAEMON" > "$WORK/s1-daemon.log" 2>&1 & PIDS+=($!)
wait_grep "$WORK/s1-daemon.log" "no upcoming alarm" 10 "daemon starts empty"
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
wait_grep "$WORK/s1-daemon.log" "next alarm .*Logic test" 10 "watcher reschedules"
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
HOME=$H DBUS_SESSION_BUS_ADDRESS=$ADDR timeout 6 "$DAEMON" > "$WORK/s3-daemon.log" 2>&1
wait_grep "$WORK/s3-daemon.log" "missed alarm recorded" 5 "old miss recorded"
grep -q "Notify" "$WORK/s3-fake.log" && fail "old missed alarm must not fire"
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
PY
HOME=$H env -u DBUS_SESSION_BUS_ADDRESS timeout 6 "$DAEMON" > "$WORK/s4-daemon.log" 2>&1
wait_grep "$WORK/s4-daemon.log" "FIRE test-2" 5 "fires without bus"
wait_grep "$WORK/s4-daemon.log" "notification NOT delivered: no session bus" 5 "honest no-bus log"
wait_grep "$WORK/s4-daemon.log" "sound: no-op" 5 "honest sound no-op log"
echo "scenario 4 PASS"
echo "ALL PASS (logs: $WORK)"
