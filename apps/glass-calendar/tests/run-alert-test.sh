#!/bin/sh
# Build + run the calendar alert tests:
#  1. backend harness (alertMinutes scopes, VALARM export/import)
#  2. glass-calendard end-to-end against a fake
#     org.freedesktop.Notifications server on a private session
#     bus (due alert fires, no-alert/EXDATE/declined/stale do not,
#     snooze refires, restart does not refire, --check lists the
#     next all-day alert at its 09:00 anchor).
# Needs Qt6 Core/Qml/Network/DBus dev files (pkg-config), moc,
# python3 and dbus-run-session. All state lands in a throwaway
# XDG_DATA_HOME; TMPDIR is honoured for the build.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
"$moc" "$app/src/caldav.h" -o "$work/moc_caldav.cpp"
"$moc" "$app/daemon/main.cpp" -o "$work/main.moc"
"$moc" "$app/daemon/tests/fake-notifications.cpp" \
    -o "$work/fake-notifications.moc"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/alert-test.cpp" "$app/src/backend.cpp" \
    "$app/src/caldav.cpp" "$app/src/icalendar.cpp" \
    "$work/moc_backend.cpp" "$work/moc_caldav.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Network) \
    -o "$work/alert-test"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" -I"$work" \
    "$app/daemon/main.cpp" "$app/src/backend.cpp" \
    "$app/src/caldav.cpp" "$app/src/icalendar.cpp" \
    "$work/moc_backend.cpp" "$work/moc_caldav.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6DBus Qt6Qml Qt6Network) \
    -o "$work/glass-calendard"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$work" \
    "$app/daemon/tests/fake-notifications.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus) \
    -o "$work/fake-notifications"

mkdir -p "$work/data" "$work/config"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    "$work/alert-test"

# --- daemon end-to-end ---------------------------------------------
# Seed events relative to now: due, no-alert, recurring due,
# EXDATE-skipped, declined, stale (baselined), future all-day.
mkdir -p "$work/daemon-data/GlassOS/glass-calendar"
python3 - "$work/daemon-data/GlassOS/glass-calendar/events.json" <<'PYEOF'
import json, sys
from datetime import datetime, timedelta
now = datetime.now()
def ev(id, title, start, alert, **kw):
    e = {"id": id, "title": title,
         "date": start.strftime("%Y-%m-%d"),
         "time": start.strftime("%H:%M") if kw.pop("timed", True) else "",
         "endTime": "", "endDate": "", "location": kw.pop("location", ""),
         "notes": "", "color": "blue", "rrule": kw.pop("rrule", ""),
         "exdates": kw.pop("exdates", []), "alertMinutes": alert,
         "kind": "event", "status": "", "selfPartstat": kw.pop("selfPartstat", "")}
    e.update(kw)
    return e
events = [
    ev("soon", "Soon", now + timedelta(minutes=3), 15, location="Room 1"),
    ev("noalert", "NoAlert", now + timedelta(minutes=3), -1),
    ev("daily", "Daily", now - timedelta(days=1) + timedelta(minutes=2), 5,
       rrule="FREQ=DAILY"),
    ev("skipped", "Skipped", now - timedelta(days=1) + timedelta(minutes=2), 5,
       rrule="FREQ=DAILY", exdates=[now.strftime("%Y-%m-%d")]),
    ev("declined", "Declined", now + timedelta(minutes=3), 15,
       selfPartstat="DECLINED"),
    ev("stale", "Stale", now - timedelta(hours=2), 15),
    ev("allday", "AllDayFuture", now + timedelta(days=3), 1440, timed=False),
]
with open(sys.argv[1], "w") as f:
    json.dump(events, f)
PYEOF

cat > "$work/daemon-run.sh" <<'EOS'
#!/bin/sh
set -eu
work=$1
export XDG_DATA_HOME="$work/daemon-data" XDG_CONFIG_HOME="$work/config"
export GLASS_CALENDAR_TEST_HARNESS=1 GLASS_CALENDARD_SNOOZE_SECONDS=2 FAKE_NOTIFICATIONS_SNOOZE=1
"$work/fake-notifications" > "$work/fake.log" 2>&1 &
fake_pid=$!
# Wait for the fake server to own the name before the daemon fires.
i=0
while ! grep -q "ready" "$work/fake.log" 2>/dev/null; do
    i=$((i + 1)); [ $i -gt 50 ] && { echo "FAIL fake server start"; exit 1; }
    sleep 0.2
done
"$work/glass-calendard" --check > "$work/check.log" 2>&1
"$work/glass-calendard" > "$work/daemon.log" 2>&1 &
daemon_pid=$!
# Expect Soon + Daily, then the snoozed Soon again (3 Notify lines).
i=0
while [ "$(grep -c 'Notify id=' "$work/fake.log" || true)" -lt 3 ]; do
    i=$((i + 1))
    if [ $i -gt 75 ]; then
        echo "FAIL expected 3 notifications"; cat "$work/fake.log" "$work/daemon.log"
        kill $daemon_pid $fake_pid 2>/dev/null || true; exit 1
    fi
    sleep 0.2
done
sleep 2
kill $daemon_pid 2>/dev/null || true
wait $daemon_pid 2>/dev/null || true
count1=$(grep -c 'Notify id=' "$work/fake.log")
# Restart: fired state dedupes, nothing refires.
"$work/glass-calendard" >> "$work/daemon.log" 2>&1 &
daemon_pid=$!
sleep 3
kill $daemon_pid $fake_pid 2>/dev/null || true
count2=$(grep -c 'Notify id=' "$work/fake.log")
echo "notifications first run: $count1, after restart: $count2"
[ "$count1" -eq 3 ] || { echo "FAIL first-run count"; cat "$work/fake.log"; exit 1; }
[ "$count2" -eq 3 ] || { echo "FAIL restart refired"; cat "$work/fake.log"; exit 1; }
grep -q 'summary="Soon"' "$work/fake.log" || { echo "FAIL Soon missing"; exit 1; }
grep -q 'summary="Daily"' "$work/fake.log" || { echo "FAIL Daily missing"; exit 1; }
grep -q 'Room 1' "$work/fake.log" || { echo "FAIL location in body"; exit 1; }
for absent in NoAlert Skipped Declined Stale AllDayFuture; do
    if grep -q "summary=\"$absent\"" "$work/fake.log"; then
        echo "FAIL $absent must not alert"; exit 1
    fi
done
# Leaked production env (batch546): no harness opt-in, a huge
# missed window + 2s snooze must be ignored -- Stale (2h old,
# default grace 15min) stays silent, count unchanged.
unset GLASS_CALENDAR_TEST_HARNESS
export GLASS_CALENDARD_MISSED_MINUTES=100000 GLASS_CALENDARD_SNOOZE_SECONDS=2
rm -f "$work/daemon-data/GlassOS/glass-calendar/alertd-state.json"
"$work/fake-notifications" >> "$work/fake.log" 2>&1 &
fake_pid=$!
sleep 1
"$work/glass-calendard" >> "$work/daemon.log" 2>&1 &
daemon_pid=$!
sleep 4
kill $daemon_pid $fake_pid 2>/dev/null || true
if grep -q 'summary="Stale"' "$work/fake.log"; then
    echo "FAIL leaked GLASS_CALENDARD_* honoured without harness"; cat "$work/fake.log"; exit 1
fi
echo "PASS leaked calendard env ignored without harness"
grep -q 'AllDayFuture' "$work/check.log" || { echo "FAIL --check lists all-day"; cat "$work/check.log"; exit 1; }
grep -q 'T09:00' "$work/check.log" || { echo "FAIL all-day 09:00 anchor"; cat "$work/check.log"; exit 1; }
echo "PASS daemon fires due + recurring, snooze refires, restart dedupes"
echo "PASS no-alert/EXDATE/declined/stale stay silent; --check anchor"
EOS
chmod +x "$work/daemon-run.sh"
dbus-run-session -- "$work/daemon-run.sh" "$work"
echo "ALL PASS (alert backend + daemon)"
