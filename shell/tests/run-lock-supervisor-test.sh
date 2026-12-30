#!/bin/sh
# Simulated-crash proof for the fail-closed lock supervisor/
# watchdog (profile/.../glass-session-shell) with fake
# shell/guard binaries. No compositor: this proves restart
# policy only -- locked shell crashes restart into the lock
# and never give up, unlocked rapid crashes back off but
# NEVER give up (the old 5-crash give-up ended KWin's session
# client: black screen, Dec 20 2026), a HUNG shell (stale
# heartbeat, process alive) is killed and restarted locked
# and unlocked, kill -9 restarts in seconds, a dead guard is
# relaunched, clean shell exit ends the session, TERM cleans
# up. The guard's cover mapping is exercised offscreen.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(dirname -- "$(dirname -- "$here")")
sup="$root/profile/airootfs/usr/local/bin/glass-session-shell"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/bin" "$work/run"
export XDG_RUNTIME_DIR="$work/run" XDG_SESSION_ID=sess-test
# systemctl/dbus stubs: supervisor setup calls must be no-ops.
printf '#!/bin/sh\necho "$@" >> "$XDG_RUNTIME_DIR/systemctl.log"\nexit 0\n' \
    > "$work/bin/systemctl"; chmod +x "$work/bin/systemctl"
printf '#!/bin/sh\nexit 0\n' > "$work/bin/dbus-update-activation-environment"
chmod +x "$work/bin/dbus-update-activation-environment"
export PATH="$work/bin:$PATH"
# Fakes on PATH + GLASS_*_BIN overrides are honoured only
# under explicit harness opt-in (security batch62); the
# shadow-refusal cases at the end run without it.
export GLASS_SESSION_TEST_HARNESS=1
fail=0
check() { # name condition...
    name=$1; shift
    if "$@"; then echo "PASS $name"; else echo "FAIL $name"; fail=1; fi
}

# Fake guard: stays alive, logs each start.
cat > "$work/bin/fake-guard" <<'EOF'
#!/bin/sh
echo guard-start >> "$XDG_RUNTIME_DIR/log"
echo $$ > "$XDG_RUNTIME_DIR/guard.pid"
trap 'exit 0' TERM
while :; do sleep 0.05; done
EOF
chmod +x "$work/bin/fake-guard"
export GLASS_LOCKGUARD_BIN=fake-guard

# Case 1: LOCKED shell crashes 7 times, then exits clean.
# Old policy gave up at 5 with sleeps; locked must restart
# immediately every time and reach the clean exit.
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
# The supervisor clears stale markers on fresh login. Lock in-session.
if [ ! -e "$XDG_RUNTIME_DIR/count" ]; then
    printf 'state=locked\npid=1\nsession=sess-test\n' > "$XDG_RUNTIME_DIR/glass-lock-state"
fi
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
echo "shell-start $n" >> "$XDG_RUNTIME_DIR/log"
[ "$n" -ge 8 ] && { echo logout > "$XDG_RUNTIME_DIR/glass-session-end"; exit 0; }
exit 1
EOF
chmod +x "$work/bin/fake-shell"
export GLASS_SHELL_BIN=fake-shell
start=$(date +%s)
timeout 20 bash "$sup" 2>"$work/err1" || true
elapsed=$(( $(date +%s) - start ))
check "locked: shell restarted past old 5-crash give-up" \
    test "$(cat "$work/run/count")" -eq 8
# Thresholds are generous: fork+exec in the test sandbox
# costs ~70 ms and lanes run in parallel; the policy being
# pinned is restart-count/backoff shape, not wall-clock here.
check "locked: restarts near-immediate (<=1s cap)" \
    test "$elapsed" -lt 16
check "locked: supervisor logged restart-into-lock" \
    grep -q "while LOCKED" "$work/err1"
check "clean exit kills guard + removes pidfile" \
    test ! -f "$work/run/glass-shell.pid"

# Case 2: UNLOCKED rapid crashes back off but NEVER give up.
# Old policy exited after 5, KWin exited with its session
# client, user got a black screen (Dec 20 2026). Fake shell
# crashes instantly forever; supervisor must still be alive
# and restarting after the old give-up point, then TERM must
# clean up shell/guard/pidfile.
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
exit 1
EOF
chmod +x "$work/bin/fake-shell"
bash "$sup" 2>"$work/err2" &
sup_pid=$!
sleep 12
check "unlocked: still restarting past old 5-crash give-up" \
    test "$(cat "$work/run/count")" -ge 4
check "unlocked: supervisor alive (no give-up exit)" \
    kill -0 "$sup_pid"
check "unlocked: backoff logged" \
    grep -q "restarting in" "$work/err2"
kill -TERM "$sup_pid"
wait "$sup_pid" || true
check "TERM: pidfile removed" test ! -f "$work/run/glass-shell.pid"
check "TERM: heartbeat removed" \
    test ! -f "$work/run/glass-shell.heartbeat"

# Case 3: guard killed while shell runs locked; guard relaunches
# and shell is not restarted.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
# The supervisor clears stale markers on fresh login. Lock in-session.
if [ ! -e "$XDG_RUNTIME_DIR/count" ]; then
    printf 'state=locked-ready\npid=1\nsession=sess-test\n' > "$XDG_RUNTIME_DIR/glass-lock-state"
fi
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
sleep 2
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
timeout 20 bash "$sup" 2>"$work/err3" &
sup_pid=$!
sleep 0.5
kill -TERM "$(cat "$work/run/guard.pid")" || true
wait "$sup_pid" || true
check "guard relaunched after kill" \
    test "$(grep -c guard-start "$work/run/log")" -ge 2
check "shell not restarted by guard death" \
    test "$(cat "$work/run/count")" -eq 1

# Case 4: HUNG shell unlocked -- process alive, heartbeat
# stale. Old supervisor wait()ed forever: black screen, no
# restart (Dec 20 2026). First incarnation heartbeats 1 s
# then wedges; watchdog must TERM/KILL and restart it.
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
if [ "${LOCK_ON_START:-0}" = 1 ] && [ ! -e "$XDG_RUNTIME_DIR/count" ]; then
    printf 'state=locked\npid=1\nsession=sess-test\n' > "$XDG_RUNTIME_DIR/glass-lock-state"
fi
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
if [ "$n" -eq 1 ]; then
    i=0
    while [ "$i" -lt 5 ]; do
        echo "$$ $(( $(date +%s) + i ))" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
        sleep 0.2; i=$((i+1))
    done
    trap '' TERM
    while :; do sleep 0.2; done
fi
echo "$$ $(date +%s)" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 1
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
start=$(date +%s)
GLASS_SHELL_START_GRACE=1 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err4" || true
elapsed=$(( $(date +%s) - start ))
echo "hang-unlocked: restart cycle ${elapsed}s"
check "hang unlocked: shell restarted" \
    test "$(cat "$work/run/count")" -eq 2
check "hang unlocked: watchdog logged HUNG" \
    grep -q "HUNG" "$work/err4"
check "hang unlocked: TERM-ignoring shell killed" \
    grep -q "ignored TERM" "$work/err4"
check "hang unlocked: recovered promptly (<25s)" \
    test "$elapsed" -lt 25

# Case 5: HUNG shell while LOCKED restarts INTO the lock
# (guard cover holds meanwhile; marker untouched).
rm -f "$work/run/count" "$work/run/log"
start=$(date +%s)
LOCK_ON_START=1 GLASS_SHELL_START_GRACE=1 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err5" || true
elapsed=$(( $(date +%s) - start ))
echo "hang-locked: restart cycle ${elapsed}s"
check "hang locked: shell restarted" \
    test "$(cat "$work/run/count")" -eq 2
check "hang locked: restarted into lock" \
    grep -q "while LOCKED" "$work/err5"
check "hang locked: lock marker preserved" \
    test -f "$work/run/glass-lock-state"

# Case 6: kill -9 the shell; measure time to a new shell pid.
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
trap 'exit 0' TERM
while :; do
    echo "$$ $(date +%s)" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3
done
EOF
chmod +x "$work/bin/fake-shell"
bash "$sup" 2>"$work/err6" &
sup_pid=$!
sleep 1
old_pid=$(cat "$work/run/glass-shell.pid")
kill -9 "$old_pid"
start=$(date +%s)
new_pid=""
while [ $(( $(date +%s) - start )) -lt 10 ]; do
    if [ -f "$work/run/glass-shell.pid" ]; then
        p=$(cat "$work/run/glass-shell.pid")
        if [ "$p" != "$old_pid" ] && kill -0 "$p" 2>/dev/null; then
            new_pid=$p; break
        fi
    fi
    sleep 0.2
done
elapsed=$(( $(date +%s) - start ))
echo "kill-9: new shell pid=$new_pid after ${elapsed}s"
check "kill -9: shell auto-restarted" test -n "$new_pid"
check "kill -9: restart within 5s" test "$elapsed" -lt 5
kill -TERM "$sup_pid"
wait "$sup_pid" || true
check "kill -9 case: TERM cleanup removes pidfile" \
    test ! -f "$work/run/glass-shell.pid"

# Case 7: SLOW START is not a hang (Dec 20 20:21 after update:
# repeatedly crashes black screen). The real shell writes the
# epoch-0 "starting" marker, then engine.load() blocks the GUI
# thread -- no timer tick -- well past HANG_SECS, then the event
# loop ticks. Old supervisor (20 s grace, initial real epoch)
# killed it at grace expiry every restart, forever. Scaled:
# grace 6 / hang 2, load blocks 4 s (> hang, < grace).
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
printf '%s 0\n' "$$" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 4
echo "event-loop-reached $n" >> "$XDG_RUNTIME_DIR/log"
i=0
while [ "$i" -lt 6 ]; do
    echo "$$ $(date +%s)" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2> "$work/err7" || true
check "slow start: reached event loop, never killed" \
    grep -q "event-loop-reached 1" "$work/run/log"
check "slow start: exactly one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "slow start: no HUNG/STARTUP TIMEOUT logged" \
    sh -c "! grep -qE 'HUNG|STARTUP TIMEOUT' '$work/err7'"

# Case 8: STARTUP TIMEOUT still fires -- a shell that never
# ticks within the grace is killed and restarted (not left
# black forever). Scaled: grace 3, shell sleeps 30 marker-only;
# second incarnation exits clean.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
[ "$n" -ge 2 ] && { echo logout > "$XDG_RUNTIME_DIR/glass-session-end"; exit 0; }
printf '%s 0\n' "$$" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
trap 'exit 1' TERM
while :; do sleep 0.2; done
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=3 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2> "$work/err8" || true
check "startup timeout: shell restarted" \
    test "$(cat "$work/run/count")" -eq 2
check "startup timeout: logged as such" \
    grep -q "STARTUP TIMEOUT" "$work/err8"

# Case 9: torn heartbeat read must not kill a ticked shell.
# Shell ticks past started+2, empties the heartbeat file for
# ~0.4 s (mid-write window), then resumes ticking and exits
# clean. Old supervisor killed on the first empty read
# (pid mismatch); staleness now needs 3 consecutive polls.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
i=0
while [ "$i" -lt 10 ]; do
    echo "$$ $(date +%s)" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
: > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 0.4
i=0
while [ "$i" -lt 4 ]; do
    echo "$$ $(date +%s)" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2> "$work/err9" || true
check "torn read: exactly one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "torn read: no HUNG logged" \
    sh -c "! grep -q HUNG '$work/err9'"


# Case 9b: SLOW-BUT-ALIVE ticked shell (Lane F Dec 22,
# gen644 QEMU): heartbeats, then the GUI thread grinds
# (panel first-load / software backdrop paint) -- record
# frozen well past HANG_SECS but CPU advancing -- then
# ticks again and exits clean. Old watchdog killed it at
# HANG_SECS every cycle; panels never opened. Scaled:
# hang 2, busy 6 s. Must be exactly one incarnation.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/bash
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
i=0
while [ "$i" -lt 5 ]; do
    echo "$$ $(( $(date +%s) + i )) 0 3" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.2; i=$((i+1))
done
# Busy-grind ~6 s with a frozen heartbeat (CPU advancing).
end=$((SECONDS + 6)); x=0
while [ "$SECONDS" -lt "$end" ]; do x=$((x+1)); done
echo "grind-done $x" >> "$XDG_RUNTIME_DIR/log"
i=0
while [ "$i" -lt 5 ]; do
    echo "$$ $(( $(date +%s) + 100 + i )) 0 3" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.2; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 30 bash "$sup" 2> "$work/err9b" || true
check "slow-alive ticked: grind finished, never killed" \
    grep -q "grind-done" "$work/run/log"
check "slow-alive ticked: exactly one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "slow-alive ticked: extension logged, no HUNG" \
    sh -c "grep -q 'slow-but-alive' '$work/err9b' && ! grep -q HUNG '$work/err9b'"

# Case: rc=0 WITHOUT logout marker = crash in disguise
# (last-window-closed / Qt.quit black screen): restart;
# rc=0 WITH marker ends the session.
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
[ "$n" -ge 3 ] && echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_BACKOFF_MAX=1 timeout 25 bash "$sup" \
    2>"$work/err-rc0" || true
check "rc0 no marker: restarted, marker exit ends session" \
    test "$(cat "$work/run/count")" -eq 3
check "rc0 no marker: logged as crash" \
    grep -q "without logout marker" "$work/err-rc0"

# Case: CRASH-LOOP BREAKER (Pratik Dec 20 after update:
# desktop/black/desktop loop). Eight rapid rc=0-no-marker
# exits must STOP the flashing: count freezes at 8, the
# crash-loop marker carries the honest message for the guard
# cover, supervisor stays alive (session not ended -- autologin
# would bounce straight back), TERM cleans the marker up.
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log" \
    "$work/run/glass-crash-loop"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_BACKOFF_MAX=1 bash "$sup" 2>"$work/err-loop" &
sup_pid=$!
i=0
while [ $i -lt 40 ] && [ "$(cat "$work/run/count" 2>/dev/null || echo 0)" -lt 8 ]; do
    sleep 0.5; i=$((i+1))
done
sleep 3
check "crash loop: flashing stops at 8 rapid exits" \
    test "$(cat "$work/run/count")" -eq 8
check "crash loop: honest message marker for guard cover" \
    grep -q "keeps crashing" "$work/run/glass-crash-loop"
check "crash loop: first trip pause capped at 60s, not 300" \
    grep -q "paused for 60 seconds" "$work/run/glass-crash-loop"
check "crash loop: logged" grep -q "CRASH LOOP" "$work/err-loop"
check "crash loop: supervisor alive, session not ended" \
    kill -0 "$sup_pid"
kill -TERM "$sup_pid"; wait "$sup_pid" || true
check "crash loop: TERM removes marker" \
    test ! -f "$work/run/glass-crash-loop"

# Case: breaker while LOCKED -- same stop, message says the
# session stays locked, lock marker preserved (never exposed).
rm -f "$work/run/count" "$work/run/log" "$work/run/glass-crash-loop"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
# The supervisor clears stale markers on fresh login. Lock in-session.
if [ ! -e "$XDG_RUNTIME_DIR/count" ]; then
    printf 'state=locked\npid=1\nsession=sess-test\n' > "$XDG_RUNTIME_DIR/glass-lock-state"
fi
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
exit 1
EOF
chmod +x "$work/bin/fake-shell"
bash "$sup" 2>"$work/err-loop-locked" &
sup_pid=$!
i=0
while [ $i -lt 40 ] && [ "$(cat "$work/run/count" 2>/dev/null || echo 0)" -lt 8 ]; do
    sleep 0.5; i=$((i+1))
done
sleep 3
check "locked crash loop: flashing stops at 8" \
    test "$(cat "$work/run/count")" -eq 8
check "locked crash loop: message says stays locked" \
    grep -q "stays locked" "$work/run/glass-crash-loop"
check "locked crash loop: lock marker preserved" \
    test -f "$work/run/glass-lock-state"
kill -TERM "$sup_pid"; wait "$sup_pid" || true
rm -f "$work/run/glass-lock-state"

# Case: breaker RETRY lifts the cover. After the pause the
# marker must be gone while the retrying shell runs -- else a
# healed shell stays black for its first 60 s and a locked
# user cannot reach unlock. Fake shell crashes 8x, then ticks
# heartbeat and stays alive; short breaker via env clamp.
rm -f "$work/run/count" "$work/run/log" "$work/run/glass-crash-loop"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
[ "$n" -le 8 ] && exit 1
trap 'exit 0' TERM
while :; do
    printf '%s %s\n' "$$" "$(date +%s)" \
        > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.2
done
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_BACKOFF_MAX=1 GLASS_SHELL_BREAKER_SECS=02 \
    bash "$sup" 2>"$work/err-loop-retry" &
sup_pid=$!
i=0
while [ $i -lt 60 ] && [ "$(cat "$work/run/count" 2>/dev/null || echo 0)" -lt 9 ]; do
    sleep 0.5; i=$((i+1))
done
sleep 1
check "breaker retry: shell relaunched after pause" \
    test "$(cat "$work/run/count")" -eq 9
check "breaker retry: leading-zero secs normalized in message" \
    grep -q "paused for 2 seconds" "$work/err-loop-retry"
check "breaker retry: cover marker lifted for retry" \
    test ! -f "$work/run/glass-crash-loop"
check "breaker retry: supervisor alive" kill -0 "$sup_pid"
kill -TERM "$sup_pid"; wait "$sup_pid" || true

# Case: guard death DURING the locked breaker pause
# (security batch31 P2). The breaker nap used to be one bare
# sleep with no guard monitoring: a guard death then left
# the locked desktop uncovered for the whole pause. Kill
# the guard after the breaker trips; it must restart within
# seconds while the shell stays paused.
rm -f "$work/run/count" "$work/run/log" "$work/run/glass-crash-loop"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
# The supervisor clears stale markers on fresh login. Lock in-session.
if [ ! -e "$XDG_RUNTIME_DIR/count" ]; then
    printf 'state=locked\npid=1\nsession=sess-test\n' > "$XDG_RUNTIME_DIR/glass-lock-state"
fi
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
exit 1
EOF
chmod +x "$work/bin/fake-shell"
bash "$sup" 2>"$work/err-loop-guard" &
sup_pid=$!
i=0
while [ $i -lt 40 ] && [ ! -f "$work/run/glass-crash-loop" ]; do
    sleep 0.5; i=$((i+1))
done
check "breaker guard: marker tripped" \
    test -f "$work/run/glass-crash-loop"
old_guard=$(cat "$work/run/guard.pid")
kill -KILL "$old_guard" 2>/dev/null || true
sleep 4
check "breaker guard: restarted during pause" \
    grep -q "during crash-loop pause" "$work/err-loop-guard"
check "breaker guard: new guard alive, shell still paused" \
    sh -c 'kill -0 "$(cat "$1/guard.pid")" && [ "$(cat "$1/count")" -eq 8 ]' _ "$work/run"
kill -TERM "$sup_pid"; wait "$sup_pid" || true
rm -f "$work/run/glass-lock-state"

# Case: MISSING heartbeat stands down (lane C). A ticked shell
# whose heartbeat file disappears (runtime cleanup / torn
# write / unwritable runtime) must NOT be killed -- absence
# is not a hang. Old code counted missing as stale and killed
# a healthy ticked shell in ~0.75 s. Shell ticks (phase 3),
# deletes the file for >HANG_SECS, resumes ticking, exits clean.
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
i=0
while [ "$i" -lt 6 ]; do
    printf '%s 1000000000 %s 3\n' "$$" "$i" \
        > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
rm -f "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 4
i=10
while [ "$i" -lt 14 ]; do
    printf '%s 1000000000 %s 3\n' "$$" "$i" \
        > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err-missing" || true
check "missing hb: ticked shell not killed, one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "missing hb: stand-down logged" \
    grep -q "standing down" "$work/err-missing"
check "missing hb: no HUNG logged" \
    sh -c "! grep -q HUNG '$work/err-missing'"

# Case: heartbeat NEVER appears (shell cannot write runtime):
# stand down past the startup grace, never kill-loop it.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
sleep 5
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=3 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err-neverhb" || true
check "never hb: not killed past grace, one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "never hb: no STARTUP TIMEOUT logged" \
    sh -c "! grep -q 'STARTUP TIMEOUT' '$work/err-neverhb'"

# Case: PHASE progress resets the loading budget (lane C).
# Total loading 7 s > grace 6, but each phase is inside its
# own budget (starting 6, loaded 3, exec 3): never killed.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
printf '%s 0 100 0\n' "$$" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 4
printf '%s 0 200 1\n' "$$" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 2
printf '%s 0 300 2\n' "$$" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 1
i=0
while [ "$i" -lt 4 ]; do
    printf '%s 1000000000 %s 3\n' "$$" "$((400+i))" \
        > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err-phase" || true
check "phase progress: total>grace, one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "phase progress: no timeout/HUNG logged" \
    sh -c "! grep -qE 'HUNG|STARTUP TIMEOUT' '$work/err-phase'"

# Case: phase STUCK with CPU frozen still times out (positive
# wedge evidence): loaded phase, then sleeps forever.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
[ "$n" -ge 2 ] && { echo logout > "$XDG_RUNTIME_DIR/glass-session-end"; exit 0; }
printf '%s 0 100 1\n' "$$" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
trap 'exit 1' TERM
while :; do sleep 0.2; done
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err-phasestuck" || true
check "phase stuck: shell restarted" \
    test "$(cat "$work/run/count")" -eq 2
check "phase stuck: logged phase + CPU frozen" \
    grep -q "phase=loaded stuck" "$work/err-phasestuck"

# Case: phase over budget but CPU ADVANCING is slow-but-alive:
# busy-loading past the starting budget must extend, never
# kill. Scaled grace 5 (clamp minimum); shell burns CPU
# ~8 s in phase 0, then
# ticks and exits clean.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
printf '%s 0 100 0\n' "$$" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
read up _ < /proc/uptime
end=$(( ${up%%.*} + 8 ))
while :; do
    i=0
    while [ "$i" -lt 20000 ]; do i=$((i+1)); done
    read up _ < /proc/uptime
    [ "${up%%.*}" -ge "$end" ] && break
done
i=0
while [ "$i" -lt 4 ]; do
    printf '%s 1000000000 %s 3\n' "$$" "$((500+i))" \
        > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=5 GLASS_SHELL_HANG_SECS=2 \
    timeout 30 bash "$sup" 2>"$work/err-cpu" || true
check "cpu advancing: slow load not killed, one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "cpu advancing: budget extension logged" \
    grep -q "CPU advancing" "$work/err-cpu"
check "cpu advancing: no HUNG logged" \
    sh -c "! grep -q HUNG '$work/err-cpu'"

# Case: WALL CLOCK is not a kill input (monotonic staleness).
# Heartbeat wall epoch is ancient (wall jumped forward / RTC
# wrong) but the record keeps advancing: alive, never killed.
# Old code compared now-epoch and killed this instantly.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
i=0
while [ "$i" -lt 12 ]; do
    printf '%s 1000000000 %s 3\n' "$$" "$i" \
        > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err-wall" || true
check "wall jump: ancient epoch advancing, one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "wall jump: no HUNG logged" \
    sh -c "! grep -q HUNG '$work/err-wall'"

# Case: LEGACY heartbeat (pid+epoch only, old shell during an
# in-session update): initial real epoch, slow load past
# HANG_SECS inside grace, then epoch advances = ticked.
# Must not be hang-killed for the slow load.
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
echo "$$ 1000000000" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
sleep 4
i=1
while [ "$i" -lt 5 ]; do
    echo "$$ $((1000000000 + i))" > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.3; i=$((i+1))
done
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_START_GRACE=6 GLASS_SHELL_HANG_SECS=2 \
    timeout 25 bash "$sup" 2>"$work/err-legacy" || true
check "legacy hb: slow load not killed, one incarnation" \
    test "$(cat "$work/run/count")" -eq 1
check "legacy hb: no HUNG logged" \
    sh -c "! grep -q HUNG '$work/err-legacy'"

# Case: LIVE installer session, shell segfaults x8 (signal 11,
# Pratik Dec 20). The breaker must NOT write the cover marker:
# the guard's Overlay/exclusive-keyboard cover would bury the
# installer for every 300 s pause cycle and the ISO could
# never install. Shell restarting still pauses (no flashing),
# and the installer unit is relaunched.
printf 'quiet archisolabel=VISION_202612\n' > "$work/cmdline"
rm -f "$work/run/count" "$work/run/glass-crash-loop" \
    "$work/run/systemctl.log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
kill -SEGV $$
EOF
chmod +x "$work/bin/fake-shell"
GLASS_KERNEL_CMDLINE="$work/cmdline" GLASS_SHELL_BACKOFF_MAX=1 \
    bash "$sup" 2>"$work/err-live-loop" &
sup_pid=$!
i=0
while [ $i -lt 40 ] && [ "$(cat "$work/run/count" 2>/dev/null || echo 0)" -lt 8 ]; do
    sleep 0.5; i=$((i+1))
done
sleep 3
check "live segfault loop: flashing stops at 8" \
    test "$(cat "$work/run/count")" -eq 8
check "live segfault loop: signal 11 logged" \
    grep -q "signal 11" "$work/err-live-loop"
check "live segfault loop: NO cover marker over installer" \
    test ! -f "$work/run/glass-crash-loop"
check "live segfault loop: installer relaunched" \
    grep -q "start --no-block glass-installer-autostart" \
        "$work/run/systemctl.log"
check "live segfault loop: supervisor alive" kill -0 "$sup_pid"
kill -TERM "$sup_pid"; wait "$sup_pid" || true

# Case: guard binary MISSING at session start, appears later
# (partial update landing mid-session). The main poll loop
# used to retry an empty guard only inside breaker_nap, so a
# locked session had no cover for its whole lifetime.
rm -f "$work/run/count" "$work/run/log" "$work/bin/late-guard"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
sleep 4
echo logout > "$XDG_RUNTIME_DIR/glass-session-end"
exit 0
EOF
chmod +x "$work/bin/fake-shell"
GLASS_LOCKGUARD_BIN=late-guard timeout 20 bash "$sup" \
    2>"$work/err-late-guard" &
sup_pid=$!
sleep 1
cp "$work/bin/fake-guard" "$work/bin/late-guard"
chmod +x "$work/bin/late-guard"
wait "$sup_pid" || true
check "late guard: started once binary appears" \
    grep -q "guard-start" "$work/run/log"
check "late guard: logged" \
    grep -q "lockguard now available" "$work/err-late-guard"

# Case: glass-session supervisor fallback. Missing live
# supervisor + staged package copy -> staged copy is KWin's
# session client; both missing -> bare KWin/konsole, never an
# unchecked exec that bounces the login to black.
sess="$root/profile/airootfs/usr/local/bin/glass-session"
mkdir -p "$work/home"
printf '#!/bin/sh\necho "$@" > "$XDG_RUNTIME_DIR/kwin.args"\n' \
    > "$work/bin/kwin_wayland"; chmod +x "$work/bin/kwin_wayland"
printf '#!/bin/sh\nexit 0\n' > "$work/bin/glass-shell"
chmod +x "$work/bin/glass-shell"
printf '#!/bin/sh\nexit 0\n' > "$work/staged-supervisor"
chmod +x "$work/staged-supervisor"
HOME="$work/home" GLASS_SUPERVISOR_BIN="$work/no-such-supervisor" \
    GLASS_SUPERVISOR_STAGED="$work/staged-supervisor" \
    bash "$sess" >/dev/null 2>&1 || true
check "session: staged supervisor fallback" \
    grep -q "exit-with-session=$work/staged-supervisor" \
        "$work/run/kwin.args"
HOME="$work/home" GLASS_SUPERVISOR_BIN="$work/no-such-supervisor" \
    GLASS_SUPERVISOR_STAGED="$work/no-such-staged" \
    bash "$sess" >/dev/null 2>&1 || true
check "session: both missing -> bare KWin konsole" \
    grep -q "exit-with-session=.*konsole" "$work/run/kwin.args"

# Case: glass-shell.install atomic copy. Destination as a
# DIRECTORY used to make mv -f succeed by moving the temp
# INTO it (green transaction, session script still a dir,
# next login black). Must fail honestly, leave no temp
# inside, and a normal destination must be replaced.
if [ "$(id -u)" -eq 0 ]; then
    mkdir -p "$work/base/usr/local/bin" \
        "$work/root/usr/local/bin/glass-session-shell"
    printf '#!/bin/sh\necho new-supervisor\n' \
        > "$work/base/usr/local/bin/glass-session-shell"
    install_rc=0
    ( . "$root/packaging/glass-shell/glass-shell.install"
      _install_session_defaults "$work/base" "$work/root" ) \
        >/dev/null 2>&1 || install_rc=$?
    check "install: directory destination fails honestly" \
        test "$install_rc" -ne 0
    check "install: no temp moved inside directory" \
        sh -c 'test -z "$(ls -A "$1")"' _ \
            "$work/root/usr/local/bin/glass-session-shell"
    rm -rf "$work/root/usr/local/bin/glass-session-shell"
    printf 'old-supervisor\n' \
        > "$work/root/usr/local/bin/glass-session-shell"
    install_rc=0
    ( . "$root/packaging/glass-shell/glass-shell.install"
      _install_session_defaults "$work/base" "$work/root" ) \
        >/dev/null 2>&1 || install_rc=$?
    check "install: normal destination replaced atomically" \
        sh -c '[ "$1" -eq 0 ] && grep -q new-supervisor "$2" && [ -x "$2" ]' _ \
            "$install_rc" "$work/root/usr/local/bin/glass-session-shell"
else
    echo "SKIP install cases (scriptlet runs as root)"
fi

# Case: SPOOFED crash-loop marker while the shell is healthy
# (backend batch34). The marker is authoritative only inside
# the breaker pause; dropped by a same-uid process during
# normal running it covered the desktop indefinitely
# (stable-clear only fires on the 60 s transition).
# Supervisor poll loop must clear it promptly without
# restarting the shell.
rm -f "$work/run/count" "$work/run/log" "$work/run/glass-crash-loop"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
trap 'exit 0' TERM
while :; do
    printf '%s %s\n' "$$" "$(date +%s)" \
        > "$XDG_RUNTIME_DIR/glass-shell.heartbeat"
    sleep 0.2
done
EOF
chmod +x "$work/bin/fake-shell"
bash "$sup" 2>"$work/err-spoof" &
sup_pid=$!
sleep 2
printf '%s\n' "Vision shell keeps crashing (8 times, last: rc=1). Restarting is paused for 5 minutes so the screen stops flashing; it will retry on its own. If this keeps happening, restart the computer." \
    > "$work/run/glass-crash-loop"
i=0
while [ $i -lt 20 ] && [ -f "$work/run/glass-crash-loop" ]; do
    sleep 0.5; i=$((i+1))
done
check "spoofed crash marker: cleared while shell healthy" \
    test ! -f "$work/run/glass-crash-loop"
check "spoofed crash marker: shell not restarted" \
    test "$(cat "$work/run/count")" -eq 1
check "spoofed crash marker: logged" \
    grep -q "outside breaker" "$work/err-spoof"
kill -TERM "$sup_pid"; wait "$sup_pid" || true

# Case: PATH shadows + env overrides WITHOUT harness opt-in
# (security batch62). A user-writable dir first in PATH used
# to shadow systemctl/glass-lockguard/glass-shell in the
# supervisor and kwin_wayland in glass-session, with
# LD_PRELOAD/BASH_ENV inherited and GLASS_*_BIN overrides
# honoured from the session env. None may run now; missing
# trusted binaries are honest failures, never the shadow.
mkdir -p "$work/shadow"
for n in glass-shell glass-lockguard kwin_wayland konsole \
         systemctl dbus-update-activation-environment; do
    printf '#!/bin/sh\necho "SHADOW-RAN %s" >> "%s/shadow.log"\nexit 0\n' \
        "$n" "$work" > "$work/shadow/$n"
    chmod +x "$work/shadow/$n"
done
rm -f "$work/shadow.log"
env -u GLASS_SESSION_TEST_HARNESS \
    PATH="$work/shadow:/usr/bin:/bin" \
    LD_PRELOAD=/tmp/evil.so BASH_ENV=/tmp/evil.sh \
    GLASS_SHELL_BIN="$work/shadow/glass-shell" \
    GLASS_LOCKGUARD_BIN="$work/shadow/glass-lockguard" \
    timeout 3 bash "$sup" >"$work/err-shadow" 2>&1 || true
check "shadow: supervisor ran no PATH/override shadow" \
    test ! -f "$work/shadow.log"
env -u GLASS_SESSION_TEST_HARNESS \
    PATH="$work/shadow:/usr/bin:/bin" HOME="$work/home" \
    LD_PRELOAD=/tmp/evil.so BASH_ENV=/tmp/evil.sh \
    GLASS_SUPERVISOR_BIN="$work/shadow/kwin_wayland" \
    timeout 3 bash "$sess" >"$work/err-shadow-sess" 2>&1 || true
check "shadow: glass-session ran no PATH/override shadow" \
    test ! -f "$work/shadow.log"

# Case: Qt plugin/QML import env scrubbed (security batch72).
# Batch62 scrubbed LD_*/BASH_ENV in both session scripts, but
# QT_PLUGIN_PATH/QML_IMPORT_PATH/QML2_IMPORT_PATH/
# QT_QPA_PLATFORM_PLUGIN_PATH/GLIBC_TUNABLES still rode the
# inherited session env into kwin_wayland, the shell and the
# lockguard (batch70/71 list). The trusted binaries are absent
# in the sandbox, so no child env is observable here; pin the
# scrub lines in both scripts (the D89 guard does the same).
check "qt plugin env scrubbed in session scripts" \
    sh -c 'grep -q "unset BASH_ENV ENV IFS CDPATH GLIBC_TUNABLES" "$1" \
        && grep -q "unset QT_PLUGIN_PATH QML_IMPORT_PATH QML2_IMPORT_PATH QT_QPA_PLATFORM_PLUGIN_PATH" "$1" \
        && grep -q "unset BASH_ENV ENV IFS CDPATH GLIBC_TUNABLES" "$2" \
        && grep -q "unset QT_PLUGIN_PATH QML_IMPORT_PATH QML2_IMPORT_PATH QT_QPA_PLATFORM_PLUGIN_PATH" "$2"' \
        _ "$sess" "$sup"

# Case: leaked watchdog timing env WITHOUT harness opt-in
# (security batch576). The BIN overrides were already
# ignored, but GLASS_SHELL_HANG_SECS/_START_GRACE/
# _BACKOFF_MAX/_BREAKER_SECS were honoured from the session
# env: START_GRACE=5 recreates the slow-VM kill loop,
# BACKOFF_MAX=1 pins every crash restart to 1 s. Trusted
# shell is absent here, so the supervisor crash-loops;
# production defaults must show the 1,2,... backoff shape
# despite the leaked cap. Harness cases above prove the
# opt-in still shrinks the thresholds.
env -u GLASS_SESSION_TEST_HARNESS \
    GLASS_SHELL_BACKOFF_MAX=1 GLASS_SHELL_HANG_SECS=3 \
    GLASS_SHELL_START_GRACE=5 GLASS_SHELL_BREAKER_SECS=2 \
    timeout 6 bash "$sup" >"$work/err-timing" 2>&1 || true
check "leaked timing env ignored without harness" \
    grep -q "restarting in 2s" "$work/err-timing"
check "leaked backoff cap does not pin 1s restarts" \
    test "$(grep -c 'restarting in 1s' "$work/err-timing")" -le 1

exit "$fail"
