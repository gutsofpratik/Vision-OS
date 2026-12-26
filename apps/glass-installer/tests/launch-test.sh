#!/usr/bin/env bash
# Launch-chain harness (Pratik Dec 21 13:22 IST: after update +
# logout-login the installer did not open at all). Proves with
# fakes, no VM: stale windowless instance replaced, healthy
# instance untouched, dead-socket fallback, non-live refusal,
# click-after-update through the autostart flock path, and the
# package scriptlet staging the launch chain atomically.
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
root_wrapper="$repo/profile/airootfs/usr/local/bin/glass-installer-root"
autostart="$repo/profile/airootfs/usr/local/bin/glass-installer-autostart"
work=$(mktemp -d)
pids=""
cleanup() { kill $pids 2>/dev/null; rm -rf "$work"; }
trap cleanup EXIT
pass=0; fail=0
check() { # name condition-rc
  if [ "$2" = 0 ]; then pass=$((pass+1)); echo "ok   $1";
  else fail=$((fail+1)); echo "FAIL $1"; fi
}

runtime="$work/runtime"; mkdir -p "$runtime"
echo "quiet archisolabel=VISION_202612" > "$work/cmdline-live"
echo "quiet root=/dev/sda2" > "$work/cmdline-installed"

# Socket holders: real unix sockets named wayland-N.
hold_socket() { # name
  python3 -c "
import socket,sys,time
s=socket.socket(socket.AF_UNIX); s.bind(sys.argv[1]); s.listen(1)
time.sleep(60)" "$runtime/$1" &
  pids="$pids $!"
  for _ in $(seq 1 50); do [ -S "$runtime/$1" ] && break; sleep 0.1; done
}
hold_socket wayland-1
sleep 0.2; hold_socket wayland-2   # newest

# Fake new installer: records its display, dies instantly on
# wayland-2 (dead-socket simulation), stays up otherwise.
mkdir -p "$work/bin"
cat > "$work/bin/fake-installer" <<EOF
#!/usr/bin/env bash
echo "\$WAYLAND_DISPLAY" >> "$work/launched.log"
[ "\$WAYLAND_DISPLAY" = "wayland-2" ] && exit 1
sleep 5
EOF
chmod +x "$work/bin/fake-installer"
# Fake running instance: comm must be exactly glass-installer.
cp "$(command -v sleep)" "$work/bin/glass-installer"

run_wrapper() { # cmdline-file
  env -i PATH=/usr/bin:/bin HOME="$work" \
    GLASS_INSTALLER_TEST_HARNESS=1 \
    GLASS_INSTALLER_CMDLINE="$1" \
    GLASS_INSTALLER_RUNTIME="$runtime" \
    GLASS_INSTALLER_BIN="$work/bin/fake-installer" \
    GLASS_INSTALLER_LAUNCH_GRACE=0.3 \
    bash "$root_wrapper" >"$work/wrapper.log" 2>&1 &
  wrapper_pid=$!
}

# 1. Non-live: refuses, launches nothing.
: > "$work/launched.log"
run_wrapper "$work/cmdline-installed"; wait $wrapper_pid; rc=$?
[ $rc = 0 ] && [ ! -s "$work/launched.log" ]; check "non-live wrapper refuses, no launch" $?

# 2. Socket fallback: newest socket dies instantly, opens on next.
: > "$work/launched.log"
run_wrapper "$work/cmdline-live"
for _ in $(seq 1 50); do grep -q wayland-1 "$work/launched.log" && break; sleep 0.1; done
grep -q wayland-2 "$work/launched.log" && grep -q wayland-1 "$work/launched.log"
check "dead newest socket falls through to live socket" $?
kill $wrapper_pid 2>/dev/null; pkill -f fake-installer 2>/dev/null; sleep 0.3

# 3. Healthy instance (live socket): untouched, no second launch.
env WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR="$runtime" \
  "$work/bin/glass-installer" 30 & healthy_pid=$!; pids="$pids $healthy_pid"
sleep 0.3; : > "$work/launched.log"
run_wrapper "$work/cmdline-live"; wait $wrapper_pid; rc=$?
kill -0 $healthy_pid 2>/dev/null && [ $rc = 0 ] && [ ! -s "$work/launched.log" ]
check "healthy instance untouched, no duplicate launch" $?
kill $healthy_pid 2>/dev/null; sleep 0.3

# 4. Stale instance (dead socket, survived logout): replaced.
env WAYLAND_DISPLAY=wayland-dead XDG_RUNTIME_DIR="$runtime" \
  "$work/bin/glass-installer" 30 & stale_pid=$!
sleep 0.3; : > "$work/launched.log"
run_wrapper "$work/cmdline-live"
for _ in $(seq 1 50); do [ -s "$work/launched.log" ] && break; sleep 0.1; done
if kill -0 $stale_pid 2>/dev/null; then stale_alive=1; else stale_alive=0; fi
[ $stale_alive = 0 ] && [ -s "$work/launched.log" ]
check "stale windowless instance killed, fresh installer opens" $?
kill $wrapper_pid 2>/dev/null; pkill -f fake-installer 2>/dev/null; sleep 0.3

# 5. Click after update: flock held by stale instance, autostart
#    must still reach the wrapper and open the NEW installer.
env WAYLAND_DISPLAY=wayland-dead XDG_RUNTIME_DIR="$runtime" \
  "$work/bin/glass-installer" 30 & stale2_pid=$!
( flock -x 9; sleep 30 ) 9>"$runtime/glass-installer-autostart.lock" &
flock_pid=$!; pids="$pids $flock_pid"
sleep 0.3
mkdir -p "$work/fakebin" "$work/home"
cat > "$work/fakebin/pkexec" <<EOF
#!/usr/bin/env bash
exec env GLASS_INSTALLER_TEST_HARNESS=1 \\
  GLASS_INSTALLER_CMDLINE="$work/cmdline-live" \\
  GLASS_INSTALLER_RUNTIME="$runtime" \\
  GLASS_INSTALLER_BIN="$work/bin/fake-installer" \\
  GLASS_INSTALLER_LAUNCH_GRACE=0.3 \\
  bash "$root_wrapper"
EOF
chmod +x "$work/fakebin/pkexec"
: > "$work/launched.log"
env PATH="$work/fakebin:/usr/bin:/bin" HOME="$work/home" \
  XDG_RUNTIME_DIR="$runtime" WAYLAND_DISPLAY=wayland-1 \
  GLASS_INSTALLER_TEST_HARNESS=1 \
  GLASS_INSTALLER_CMDLINE="$work/cmdline-live" \
  bash "$autostart" >"$work/autostart.log" 2>&1 &
auto_pid=$!
for _ in $(seq 1 50); do [ -s "$work/launched.log" ] && break; sleep 0.1; done
if kill -0 $stale2_pid 2>/dev/null; then stale2_alive=1; else stale2_alive=0; fi
[ $stale2_alive = 0 ] && grep -q wayland-1 "$work/launched.log"
check "click after update: flock-held stale replaced, new opens" $?
kill $auto_pid $flock_pid 2>/dev/null; pkill -f fake-installer 2>/dev/null; sleep 0.3

# 5b. Leaked env (batch556): no harness opt-in, a planted
# cmdline + planted binary must be ignored -- the root wrapper
# re-checks the real /proc/cmdline. Skipped on a live ISO,
# where the real cmdline passes and the real installer would
# launch instead of the fake.
if grep -q archisolabel /proc/cmdline 2>/dev/null; then
  echo "ok   leaked GLASS_INSTALLER_* ignored (skipped: live ISO)"
  pass=$((pass+1))
else
  : > "$work/launched.log"
  env -i PATH=/usr/bin:/bin HOME="$work" \
    GLASS_INSTALLER_CMDLINE="$work/cmdline-live" \
    GLASS_INSTALLER_RUNTIME="$runtime" \
    GLASS_INSTALLER_BIN="$work/bin/fake-installer" \
    GLASS_INSTALLER_LAUNCH_GRACE=0.3 \
    timeout 10 bash "$root_wrapper" >"$work/wrapper.log" 2>&1
  rc=$?
  [ $rc = 0 ] && [ ! -s "$work/launched.log" ] \
    && grep -q "not a live session" "$work/wrapper.log"
  check "leaked GLASS_INSTALLER_* ignored without harness" $?
fi

# 6. Package scriptlet stages launch chain atomically + modes.
base="$work/defaults"; dest="$work/destroot"
for f in usr/local/bin/glass-installer-root \
         usr/local/bin/glass-installer-autostart \
         usr/share/polkit-1/actions/org.glassos.Installer.policy \
         etc/polkit-1/rules.d/49-vision-live-installer.rules; do
  mkdir -p "$base/$(dirname "$f")"; echo "new $f" > "$base/$f"
  mkdir -p "$dest/$(dirname "$f")"; echo "old $f" > "$dest/$f"
done
( . "$repo/packaging/glass-installer/glass-installer.install"
  _install_launch_defaults "$base" "$dest" ); rc=$?
staged=0
for f in usr/local/bin/glass-installer-root \
         usr/local/bin/glass-installer-autostart \
         usr/share/polkit-1/actions/org.glassos.Installer.policy \
         etc/polkit-1/rules.d/49-vision-live-installer.rules; do
  grep -q "^new " "$dest/$f" || staged=1
done
[ $rc = 0 ] && [ $staged = 0 ]; check "scriptlet stages all 4 launch files over old copies" $?
[ "$(stat -c %a "$dest/usr/local/bin/glass-installer-root")" = 755 ] && \
[ "$(stat -c %a "$dest/etc/polkit-1/rules.d/49-vision-live-installer.rules")" = 644 ]
check "staged modes 755 scripts / 644 policy+rules" $?
# Directory at dest: honest refusal, no silent success.
rm "$dest/usr/local/bin/glass-installer-root"
mkdir "$dest/usr/local/bin/glass-installer-root"
( . "$repo/packaging/glass-installer/glass-installer.install"
  _install_launch_defaults "$base" "$dest" ) 2>/dev/null; rc=$?
[ $rc != 0 ]; check "scriptlet refuses directory dest honestly" $?

# 6b. Removal cleanup (packaging batch685): pre_remove deletes
# byte-identical staged copies (the pacman -Rns path on installed
# systems), leaves admin-modified copies, refuses directories.
rmdir "$dest/usr/local/bin/glass-installer-root"
cp "$base/usr/local/bin/glass-installer-root" "$dest/usr/local/bin/glass-installer-root"
echo "admin edit" > "$dest/etc/polkit-1/rules.d/49-vision-live-installer.rules"
( . "$repo/packaging/glass-installer/glass-installer.install"
  _remove_launch_defaults "$base" "$dest" ) 2>"$work/remove.log"; rc=$?
[ $rc = 0 ] && [ ! -e "$dest/usr/local/bin/glass-installer-root" ] && \
[ ! -e "$dest/usr/local/bin/glass-installer-autostart" ] && \
[ ! -e "$dest/usr/share/polkit-1/actions/org.glassos.Installer.policy" ]
check "pre_remove deletes identical staged launch files" $?
grep -q "admin edit" "$dest/etc/polkit-1/rules.d/49-vision-live-installer.rules" && \
grep -q "differs from the staged copy" "$work/remove.log"
check "pre_remove leaves admin-modified rule with warning" $?

# 7. PATH shadow: without the harness opt-in, a planted pkexec
#    early in PATH must never run (batch71); the wrapper pins
#    the trusted PATH, so in this sandbox (no trusted pkexec)
#    it fails honestly instead of exec'ing the shadow.
mkdir -p "$work/shadowbin" "$work/home7"
cat > "$work/shadowbin/pkexec" <<EOF
#!/usr/bin/env bash
echo shadow-ran >> "$work/shadow.log"
EOF
chmod +x "$work/shadowbin/pkexec"
: > "$work/shadow.log"
rm -f "$runtime/glass-installer-autostart.lock"
env PATH="$work/shadowbin:/usr/bin:/bin" HOME="$work/home7" \
  XDG_RUNTIME_DIR="$runtime" WAYLAND_DISPLAY=wayland-1 \
  GLASS_INSTALLER_CMDLINE="$work/cmdline-live" \
  LD_PRELOAD=/nonexistent/evil.so BASH_ENV=/nonexistent/evil.sh \
  timeout 15 bash "$autostart" >"$work/autostart7.log" 2>&1
[ ! -s "$work/shadow.log" ] && \
  grep -q "launching via pkexec" \
    "$work/home7/.local/state/glass-installer-autostart.log"
check "shadow pkexec never runs, wrapper reaches trusted pkexec" $?

echo "launch-test: $pass pass, $fail fail"
[ $fail = 0 ]
