#!/bin/sh
# Build + run the glass-remindd end-to-end test against a fake
# org.freedesktop.Notifications server on a private session bus:
# early + at-due + overdue-within-grace + subtask notifications
# fire, snooze refires, restart dedupes, and done/no-due/stale/
# invalid-due/done-subtask stay silent. Also asserts the daemon
# never rewrites reminders.json and --check shows the date-only
# 09:00 anchor with its early alert.
# Needs Qt6 Core/DBus dev files (pkg-config), moc, python3 and
# dbus-run-session. All state lands in a throwaway XDG_DATA_HOME.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/daemon/main.cpp" -o "$work/main.moc"
"$moc" "$app/daemon/tests/fake-notifications.cpp" \
    -o "$work/fake-notifications.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$work" -I"$app/../../common" \
    "$app/daemon/main.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6DBus) \
    -o "$work/glass-remindd"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$work" \
    "$app/daemon/tests/fake-notifications.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus) \
    -o "$work/fake-notifications"

mkdir -p "$work/config" "$work/data/GlassOS/glass-reminders"
python3 - "$work/data/GlassOS/glass-reminders" <<'PYEOF'
import json, os, sys
from datetime import datetime, timedelta
now = datetime.now()
def fmt(dt): return dt.strftime("%Y-%m-%d %H:%M")
def item(id, title, due, early="None", done=False, subtasks=None):
    return {"id": id, "title": title, "notes": "", "due": due,
            "priority": 0, "flagged": False, "done": done,
            "listId": "l1", "created": "", "completedAt": "",
            "repeat": "Never", "early": early, "location": "",
            "tags": "", "url": "", "sortOrder": 0,
            "subtasks": subtasks or []}
items = [
    # Early alert already in window (due in 3, early 15) -> fires.
    item("soon", "Soon", fmt(now + timedelta(minutes=3)),
         early="15 minutes before"),
    item("duenow", "DueNow", fmt(now - timedelta(minutes=1))),
    item("overdue", "OverdueRecent", fmt(now - timedelta(hours=2))),
    item("parent", "Parent", fmt(now + timedelta(days=2)), subtasks=[
        {"id": "s1", "title": "SubDue", "done": False, "created": "",
         "completedAt": "", "due": fmt(now - timedelta(minutes=2)),
         "flagged": False},
        {"id": "s2", "title": "SubDone", "done": True, "created": "",
         "completedAt": "", "due": fmt(now - timedelta(minutes=2)),
         "flagged": False}]),
    item("done", "DoneItem", fmt(now - timedelta(minutes=5)), done=True),
    item("nodue", "NoDue", ""),
    item("stale", "Stale", fmt(now - timedelta(days=3))),
    item("invalid", "InvalidDue", "next friday-ish"),
    item("future", "FutureDateOnly",
         (now + timedelta(days=3)).strftime("%Y-%m-%d"),
         early="1 day before"),
]
with open(os.path.join(sys.argv[1], "reminders.json"), "w") as f:
    json.dump(items, f)
with open(os.path.join(sys.argv[1], "reminder-lists.json"), "w") as f:
    json.dump([{"id": "l1", "name": "Reminders", "color": "blue"}], f)
PYEOF
before=$(md5sum "$work/data/GlassOS/glass-reminders/reminders.json")

cat > "$work/daemon-run.sh" <<'EOS'
#!/bin/sh
set -eu
work=$1
export XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config"
export GLASS_REMINDERS_TEST_HARNESS=1 GLASS_REMINDD_SNOOZE_SECONDS=2 FAKE_NOTIFICATIONS_SNOOZE=1
"$work/fake-notifications" > "$work/fake.log" 2>&1 &
fake_pid=$!
i=0
while ! grep -q "ready" "$work/fake.log" 2>/dev/null; do
    i=$((i + 1)); [ $i -gt 50 ] && { echo "FAIL fake server start"; exit 1; }
    sleep 0.2
done
"$work/glass-remindd" --check > "$work/check.log" 2>&1
"$work/glass-remindd" > "$work/daemon.log" 2>&1 &
daemon_pid=$!
# Expect Soon(early) + DueNow + OverdueRecent + SubDue, then the
# snoozed first notification again (5 Notify lines).
i=0
while [ "$(grep -c 'Notify id=' "$work/fake.log" || true)" -lt 5 ]; do
    i=$((i + 1))
    if [ $i -gt 75 ]; then
        echo "FAIL expected 5 notifications"; cat "$work/fake.log" "$work/daemon.log"
        kill $daemon_pid $fake_pid 2>/dev/null || true; exit 1
    fi
    sleep 0.2
done
sleep 2
kill $daemon_pid 2>/dev/null || true
wait $daemon_pid 2>/dev/null || true
count1=$(grep -c 'Notify id=' "$work/fake.log")
# Restart: fired state dedupes, nothing refires.
"$work/glass-remindd" >> "$work/daemon.log" 2>&1 &
daemon_pid=$!
sleep 3
kill $daemon_pid $fake_pid 2>/dev/null || true
count2=$(grep -c 'Notify id=' "$work/fake.log")
echo "notifications first run: $count1, after restart: $count2"
[ "$count1" -eq 5 ] || { echo "FAIL first-run count"; cat "$work/fake.log"; exit 1; }
[ "$count2" -eq 5 ] || { echo "FAIL restart refired"; cat "$work/fake.log"; exit 1; }
for want in Soon DueNow OverdueRecent SubDue; do
    grep -q "summary=\"$want\"" "$work/fake.log" \
        || { echo "FAIL $want missing"; cat "$work/fake.log"; exit 1; }
done
grep -q 'Due in' "$work/fake.log" || { echo "FAIL early body"; exit 1; }
grep -q 'Overdue' "$work/fake.log" || { echo "FAIL overdue body"; exit 1; }
grep -q 'subtask of' "$work/fake.log" || { echo "FAIL subtask body"; exit 1; }
grep -q 'snooze,Snooze 10 min,dismiss,Dismiss' "$work/fake.log" \
    || { echo "FAIL snooze/dismiss actions"; exit 1; }
for absent in DoneItem NoDue Stale InvalidDue SubDone Parent FutureDateOnly; do
    if grep -q "summary=\"$absent\"" "$work/fake.log"; then
        echo "FAIL $absent must not notify"; exit 1
    fi
done
# Leaked production env (batch546): no harness opt-in, a huge
# missed window + 2s snooze must be ignored -- Stale (3d old,
# default grace 1440min) stays silent, count unchanged.
unset GLASS_REMINDERS_TEST_HARNESS
export GLASS_REMINDD_MISSED_MINUTES=100000 GLASS_REMINDD_SNOOZE_SECONDS=2
rm -f "$work/data/GlassOS/glass-reminders/remindd-state.json"
"$work/fake-notifications" >> "$work/fake.log" 2>&1 &
fake_pid=$!
sleep 1
"$work/glass-remindd" >> "$work/daemon.log" 2>&1 &
daemon_pid=$!
sleep 4
kill $daemon_pid $fake_pid 2>/dev/null || true
if grep -q 'summary="Stale"' "$work/fake.log"; then
    echo "FAIL leaked GLASS_REMINDD_* honoured without harness"; cat "$work/fake.log"; exit 1
fi
echo "PASS leaked remindd env ignored without harness"
grep -q 'FutureDateOnly' "$work/check.log" \
    || { echo "FAIL --check lists date-only"; cat "$work/check.log"; exit 1; }
grep -q 'T09:00' "$work/check.log" \
    || { echo "FAIL date-only 09:00 anchor"; cat "$work/check.log"; exit 1; }
grep -q 'daemon running: no' "$work/check.log" \
    || { echo "FAIL --check daemon state"; cat "$work/check.log"; exit 1; }
echo "PASS daemon fires early/at-due/overdue/subtask, snooze refires, restart dedupes"
echo "PASS done/no-due/stale/invalid stay silent; --check 09:00 anchor"
EOS
chmod +x "$work/daemon-run.sh"
dbus-run-session -- "$work/daemon-run.sh" "$work"
after=$(md5sum "$work/data/GlassOS/glass-reminders/reminders.json")
[ "$before" = "$after" ] \
    || { echo "FAIL daemon rewrote reminders.json"; exit 1; }
[ -f "$work/data/GlassOS/glass-reminders/remindd-state.json" ] \
    || { echo "FAIL remindd-state.json missing"; exit 1; }
echo "PASS daemon never writes reminders.json; state file written"
echo "ALL PASS (reminders daemon)"
