#!/bin/sh
# Alarmd env-gate harness (security batch696): the timing and
# RTC-disable hooks (GLASS_ALARMD_MISSED_WINDOW_MIN,
# GLASS_ALARMD_RING_SECONDS, GLASS_ALARMD_RTC=off, helper
# GLASS_ALARMD_*=off) must be inert in production -- a leaked
# session/user-manager environment must not resurrect ancient
# alarms, suppress missed ones, or disable wake-from-suspend.
# They work only under explicit GLASS_CLOCK_TEST_HARNESS=1 (the
# opt-in the other daemon tests already set). Needs Qt6
# Core/DBus dev files and moc. Throwaway HOMEs, no session bus,
# fake wakealarm file, helpers pointed at /bin/true.
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
daemon=$(dirname -- "$here")
app=$(dirname -- "$daemon")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$daemon/main.cpp" -o "$work/main.moc" || exit 1
# Redirect only the production RTC node into the test HOME. Leave the
# runtime environment gate intact so a leaked WAKEALARM cannot steer a
# write, and no test needs access to a machine's real hardware alarm.
grep -q 'QStringLiteral("/sys/class/rtc/rtc0/wakealarm")' "$app/src/alarmstore.h" || exit 1
sed 's|QStringLiteral("/sys/class/rtc/rtc0/wakealarm")|qEnvironmentVariable("HOME") + QStringLiteral("/rtc-node")|' \
    "$app/src/alarmstore.h" > "$work/alarmstore.h" || exit 1
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$work" -I"$app/src" \
    "$daemon/main.cpp" "$app/src/menubarstate.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus) \
    -o "$work/glass-alarmd" || exit 1

fails=0
check() { # label condition-result
    if [ "$2" = 0 ]; then echo "PASS $1"; else echo "FAIL $1"; fails=$((fails+1)); fi
}
mkcase() { # name minutes-ago(or negative=future)
    home="$work/$1"; data="$home/.local/share/GlassOS/glass-clock"
    mkdir -p "$data"
    echo 0 > "$work/$1-wakealarm"
    echo 0 > "$work/$1/rtc-node"
    python3 - "$data" "$2" <<'PY'
import json, sys, datetime
now = datetime.datetime.now().astimezone()
ago = int(sys.argv[2])
alarm = {"id": "env-1",
         "time": (now - datetime.timedelta(minutes=ago)).strftime("%H:%M"),
         "label": "Env gate", "enabled": True, "days": "",
         "armedAt": (now - datetime.timedelta(hours=3)).isoformat()}
json.dump([alarm], open(sys.argv[1] + "/alarms.json", "w"))
json.dump({"lastRun": (now - datetime.timedelta(hours=3)).isoformat(),
           "fired": [], "missed": []},
          open(sys.argv[1] + "/alarmd-state.json", "w"))
json.dump([{"alarmSound": "none"}], open(sys.argv[1] + "/settings.json", "w"))
PY
}
run_daemon() { # name extra-env...
    name=$1; shift
    home="$work/$name"
    env -u DBUS_SESSION_BUS_ADDRESS -u GLASS_CLOCK_TEST_HARNESS \
        HOME="$home" GLASS_ALARMD_WAKEALARM="$work/$name-wakealarm" \
        GLASS_ALARMD_SYSTEMD_RUN=/bin/true GLASS_ALARMD_SYSTEMCTL=/bin/true \
        GLASS_ALARMD_RTCWAKE=/bin/true "$@" \
        timeout 6 "$work/glass-alarmd" > "$work/$name.log" 2>&1
}

# 1. Leaked huge missed window, no harness: 2 h-old alarm is
#    recorded missed under the built-in 15 min, never fired.
mkcase leaked-huge 120
run_daemon leaked-huge GLASS_ALARMD_MISSED_WINDOW_MIN=100000
grep -q 'missed alarm recorded' "$work/leaked-huge.log"; check "leaked huge window: missed recorded" $?
grep -q 'FIRE env-1' "$work/leaked-huge.log"; [ $? -ne 0 ]; check "leaked huge window: not fired" $?

# 2. Same override under the harness opt-in still works.
mkcase harness-huge 120
run_daemon harness-huge GLASS_CLOCK_TEST_HARNESS=1 GLASS_ALARMD_MISSED_WINDOW_MIN=100000
grep -q 'FIRE env-1' "$work/harness-huge.log"; check "harness huge window: fired late" $?

# 3. Leaked zero missed window, no harness: 3 min-old alarm
#    still fires late under the built-in 15 min.
mkcase leaked-zero 3
run_daemon leaked-zero GLASS_ALARMD_MISSED_WINDOW_MIN=0
grep -q 'FIRE env-1' "$work/leaked-zero.log"; check "leaked zero window: still fired" $?

# 4. Leaked GLASS_ALARMD_RTC=off, no harness: wake-from-suspend
#    is still programmed for an alarm 2 h ahead.
mkcase leaked-rtcoff -120
run_daemon leaked-rtcoff GLASS_ALARMD_RTC=off
[ "$(cat "$work/leaked-rtcoff/rtc-node")" -gt "$(date +%s)" ]; check "leaked RTC=off: wakealarm programmed" $?
[ "$(cat "$work/leaked-rtcoff-wakealarm")" = "0" ]; check "leaked WAKEALARM path ignored" $?

echo "$fails failure(s)"
[ "$fails" = 0 ]
