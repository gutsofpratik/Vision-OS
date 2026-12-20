#!/bin/sh
# Simulated-crash proof for the fail-closed lock supervisor
# (profile/.../glass-session-shell) with fake shell/guard
# binaries. No compositor: this proves restart policy only --
# locked shell crashes restart immediately and never give up,
# unlocked rapid crashes also never give up (capped backoff),
# a dead guard is
# relaunched, clean shell exit ends the session. The guard's
# cover mapping itself is exercised offscreen separately.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(dirname -- "$(dirname -- "$here")")
sup="$root/profile/airootfs/usr/local/bin/glass-session-shell"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/bin" "$work/run"
export XDG_RUNTIME_DIR="$work/run" XDG_SESSION_ID=sess-test
# systemctl/dbus stubs: supervisor setup calls must be no-ops.
for c in systemctl dbus-update-activation-environment; do
    printf '#!/bin/sh\nexit 0\n' > "$work/bin/$c"; chmod +x "$work/bin/$c"
done
export PATH="$work/bin:$PATH"
fail=0
check() { # name condition...
    name=$1; shift
    if "$@"; then echo "PASS $name"; else echo "FAIL $name"; fail=1; fi
}

# Fake guard: stays alive, logs each start.
cat > "$work/bin/fake-guard" <<'EOF'
#!/bin/sh
echo guard-start >> "$XDG_RUNTIME_DIR/log"
trap 'exit 0' TERM
while :; do sleep 0.05; done
EOF
chmod +x "$work/bin/fake-guard"
export GLASS_LOCKGUARD_BIN=fake-guard

# Case 1: LOCKED shell crashes 7 times, then exits clean.
# Old policy gave up at 5 with sleeps; locked must restart
# immediately every time and reach the clean exit.
printf 'state=locked\npid=1\nsession=sess-test\n' > "$work/run/glass-lock-state"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
echo "shell-start $n" >> "$XDG_RUNTIME_DIR/log"
[ "$n" -ge 8 ] && exit 0
exit 1
EOF
chmod +x "$work/bin/fake-shell"
export GLASS_SHELL_BIN=fake-shell
start=$(date +%s)
timeout 20 bash "$sup" 2>"$work/err1" || true
elapsed=$(( $(date +%s) - start ))
check "locked: shell restarted past old 5-crash give-up" \
    test "$(cat "$work/run/count")" -eq 8
check "locked: restarts immediate (no backoff sleeps)" \
    test "$elapsed" -lt 10
check "locked: supervisor logged restart-into-lock" \
    grep -q "while LOCKED" "$work/err1"
check "clean exit kills guard + removes pidfile" \
    test ! -f "$work/run/glass-shell.pid"

# Case 2: UNLOCKED rapid crashes NEVER give up (Pratik VM
# Dec 20: give-up = black screen, no restart). 7 crashes then
# clean exit must be reached; backoff capped via env for test.
rm -f "$work/run/glass-lock-state" "$work/run/count" "$work/run/log"
GLASS_SHELL_RESTART_DELAY_MAX=0 timeout 30 bash "$sup" 2>"$work/err2" || true
check "unlocked: restarted past old 5-crash give-up to clean exit" \
    test "$(cat "$work/run/count")" -eq 8
check "unlocked: supervisor logged restarting" \
    grep -q "restarting in" "$work/err2"

# Case 2b (security batch27): a non-numeric restart-delay cap
# must fall back to the default, not break the -gt test and
# leave the backoff growing unbounded (sleep ~forever).
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
n=$((n+1)); echo "$n" > "$XDG_RUNTIME_DIR/count"
[ "$n" -ge 2 ] && exit 0
exit 1
EOF
chmod +x "$work/bin/fake-shell"
GLASS_SHELL_RESTART_DELAY_MAX=abc timeout 10 bash "$sup" \
    2>"$work/err2b" || true
check "invalid delay cap: shell still restarted to clean exit" \
    test "$(cat "$work/run/count")" -eq 2
check "invalid delay cap: bounded 1s first backoff logged" \
    grep -q "restarting in 1s" "$work/err2b"

# Case 3: guard killed while shell runs locked; guard relaunches
# and shell is not restarted.
printf 'state=locked-ready\npid=1\nsession=sess-test\n' > "$work/run/glass-lock-state"
rm -f "$work/run/count" "$work/run/log"
cat > "$work/bin/fake-shell" <<'EOF'
#!/bin/sh
n=$(cat "$XDG_RUNTIME_DIR/count" 2>/dev/null || echo 0)
echo $((n+1)) > "$XDG_RUNTIME_DIR/count"
sleep 2
exit 0
EOF
chmod +x "$work/bin/fake-shell"
timeout 20 bash "$sup" 2>"$work/err3" &
sup_pid=$!
sleep 0.5
pkill -f fake-guard || true
wait "$sup_pid" || true
check "guard relaunched after kill" \
    test "$(grep -c guard-start "$work/run/log")" -ge 2
check "shell not restarted by guard death" \
    test "$(cat "$work/run/count")" -eq 1

exit "$fail"
