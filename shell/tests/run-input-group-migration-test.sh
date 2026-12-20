#!/bin/sh
# Batch29 P2: glass-shell.install drops human users (uid>=1000)
# from the input group (persistent evdev keylog surface);
# system accounts untouched, failures warn + retry, never fail
# the transaction. getent/gpasswd are PATH fakes recording calls.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(dirname -- "$(dirname -- "$here")")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
mkdir -p "$work/bin"
cat > "$work/bin/getent" <<'FAKE'
#!/bin/sh
case "$1:$2" in
  group:input) echo "input:x:994:pratik,glass,daemon-user,ghost" ;;
  passwd:pratik) echo "pratik:x:1000:1000::/home/pratik:/bin/bash" ;;
  passwd:glass) echo "glass:x:1001:1001::/home/glass:/bin/bash" ;;
  passwd:daemon-user) echo "daemon-user:x:999:999::/:/usr/bin/nologin" ;;
  *) exit 2 ;;
esac
FAKE
cat > "$work/bin/gpasswd" <<'FAKE'
#!/bin/sh
echo "gpasswd $*" >> "$GPASSWD_LOG"
# glass removal fails: must warn, not fail the migration
[ "$2" = glass ] && exit 1
exit 0
FAKE
chmod +x "$work/bin/getent" "$work/bin/gpasswd"
export GPASSWD_LOG="$work/calls"; : > "$GPASSWD_LOG"
PATH="$work/bin:$PATH" sh -c '
  . "$1"
  _drop_input_group
' _ "$root/packaging/glass-shell/glass-shell.install" \
  > "$work/out" 2> "$work/err"
fail=0
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; fail=1; fi; }
check "human user removed" \
  'grep -qx "gpasswd -d pratik input" "$work/calls"'
check "second human attempted" \
  'grep -qx "gpasswd -d glass input" "$work/calls"'
check "system account untouched" \
  '! grep -q daemon-user "$work/calls"'
check "unknown member skipped" \
  '! grep -q ghost "$work/calls"'
check "failure warns honestly" \
  'grep -q "WARNING could not remove glass" "$work/err"'
# No members: clean no-op.
cat > "$work/bin/getent" <<'FAKE'
#!/bin/sh
echo "input:x:994:"
FAKE
chmod +x "$work/bin/getent"; : > "$GPASSWD_LOG"
PATH="$work/bin:$PATH" sh -c '. "$1"; _drop_input_group' _ \
  "$root/packaging/glass-shell/glass-shell.install"
check "empty group is a no-op" 'test ! -s "$work/calls"'
# Installer + live image must never re-add the group.
check "installer useradd has no input group" \
  '! grep -q "wheel,render,video,input" "$root/apps/glass-installer/src/backend.cpp"'
check "live useradd has no input group" \
  '! grep -q "scanner,input" "$root/profile/airootfs/root/customize_airootfs.sh"'
exit "$fail"
