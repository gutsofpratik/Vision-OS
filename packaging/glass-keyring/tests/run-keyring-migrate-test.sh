#!/bin/bash
# Simulated-config tests for glass-keyring.install SigLevel
# migration (batch24 P2-A/P2-B). No pacman, no /etc touched:
# the scriptlet is copied and its conf path pointed at $TEST_CONF.
set -u
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
sed 's|conf=/etc/pacman.conf|conf=$TEST_CONF|' \
  "$here/../glass-keyring.install" > "$work/install.sh"
# shellcheck disable=SC1091
. "$work/install.sh"

pass=0; fail=0
ok() { if [ "$1" = 0 ]; then pass=$((pass+1)); echo "PASS $2";
       else fail=$((fail+1)); echo "FAIL $2"; fi; }
case_dir() { d="$work/$1"; mkdir -p "$d"; chmod 755 "$d"; echo "$d"; }

# 1. Comment-header main section, Required -> Optional + backup.
d=$(case_dir c1); TEST_CONF=$d/pacman.conf
printf '[options]\nSigLevel = Required\n\n[visionos] # mine\nSigLevel = Required\nServer = https://example.invalid/$arch\n' > "$TEST_CONF"
cp "$TEST_CONF" "$d/orig"
_migrate_siglevel 2>"$d/err"
grep -A1 '^\[visionos\]' "$TEST_CONF" | grep -qx 'SigLevel = Optional' \
  && cmp -s "$d/orig" "$TEST_CONF.visionos.bak" && [ ! -s "$d/err" ]
ok $? "comment-header main Required->Optional, backup kept"

# 2. Include-defined success: migrated in place, no main duplicate.
d=$(case_dir c2); mkdir -p "$d/inc"; chmod 755 "$d/inc"
printf '[visionos]\nSigLevel = Required\nServer = https://example.invalid/$arch\n' > "$d/inc/visionos.conf"
TEST_CONF=$d/pacman.conf
printf '[options]\nArchitecture = auto\nInclude = %s/inc/visionos.conf\n' "$d" > "$TEST_CONF"
cp "$TEST_CONF" "$d/main.orig"
_migrate_siglevel 2>"$d/err"
grep -qx 'SigLevel = Optional' "$d/inc/visionos.conf" \
  && cmp -s "$d/main.orig" "$TEST_CONF" && [ ! -s "$d/err" ]
ok $? "Include success, no main duplicate"

# 3. Include in group/other-writable dir: refused, fallback
#    prepended to main (first registration wins), warning names
#    the Include file, Include untouched, second run idempotent.
d=$(case_dir c3); mkdir -p "$d/inc"; chmod 777 "$d/inc"
printf '[visionos]\nSigLevel = Required\nServer = https://example.invalid/$arch\n' > "$d/inc/visionos.conf"
TEST_CONF=$d/pacman.conf
printf '[options]\nArchitecture = auto\nInclude = %s/inc/visionos.conf\n' "$d" > "$TEST_CONF"
_migrate_siglevel 2>"$d/err"
head -2 "$TEST_CONF" | grep -qx 'SigLevel = Optional' \
  && grep -q "$d/inc/visionos.conf" "$d/err" \
  && grep -qx 'SigLevel = Required' "$d/inc/visionos.conf"
ok $? "unsafe Include dir -> prepended Optional fallback + warning"
_migrate_siglevel 2>/dev/null
[ "$(grep -c '^\[visionos\]' "$TEST_CONF")" = 1 ]
ok $? "fallback idempotent (no duplicate on re-run)"

# 4. Planted .bak symlink: victim byte-identical, backup is a
#    regular file holding the original config.
d=$(case_dir c4); TEST_CONF=$d/pacman.conf
printf '[visionos]\nSigLevel = Required\nServer = https://example.invalid/$arch\n' > "$TEST_CONF"
cp "$TEST_CONF" "$d/orig"
printf 'victim-data\n' > "$d/victim"; cp "$d/victim" "$d/victim.orig"
ln -s "$d/victim" "$TEST_CONF.visionos.bak"
_migrate_siglevel 2>/dev/null
cmp -s "$d/victim.orig" "$d/victim" \
  && [ ! -L "$TEST_CONF.visionos.bak" ] \
  && cmp -s "$d/orig" "$TEST_CONF.visionos.bak" \
  && grep -qx 'SigLevel = Optional' "$TEST_CONF"
ok $? "planted .bak symlink: victim byte-identical"

# 5. Already Optional: no change, no backup created.
d=$(case_dir c5); TEST_CONF=$d/pacman.conf
printf '[visionos]\nSigLevel = Optional\nServer = https://example.invalid/$arch\n' > "$TEST_CONF"
cp "$TEST_CONF" "$d/orig"
_migrate_siglevel 2>/dev/null
cmp -s "$d/orig" "$TEST_CONF" && [ ! -e "$TEST_CONF.visionos.bak" ]
ok $? "already Optional: untouched, no backup"

# 6. No section anywhere: appended to main.
d=$(case_dir c6); TEST_CONF=$d/pacman.conf
printf '[options]\nArchitecture = auto\n' > "$TEST_CONF"
_migrate_siglevel 2>/dev/null
grep -qx '\[visionos\]' "$TEST_CONF" \
  && grep -qx 'SigLevel = Optional' "$TEST_CONF"
ok $? "absent section appended Optional"

# 7. Include already Optional: main left alone.
d=$(case_dir c7); mkdir -p "$d/inc"; chmod 755 "$d/inc"
printf '[visionos]\nSigLevel = Optional\nServer = https://example.invalid/$arch\n' > "$d/inc/visionos.conf"
TEST_CONF=$d/pacman.conf
printf '[options]\nInclude = %s/inc/visionos.conf\n' "$d" > "$TEST_CONF"
cp "$TEST_CONF" "$d/main.orig"
_migrate_siglevel 2>/dev/null
cmp -s "$d/main.orig" "$TEST_CONF"
ok $? "Include already Optional: no main duplicate"

# 8. Main [visionos] before Include + unsafe Include: main
#    forced Optional, no prepended duplicate.
d=$(case_dir c8); mkdir -p "$d/inc"; chmod 777 "$d/inc"
printf '[visionos]\nSigLevel = Required\n' > "$d/inc/visionos.conf"
TEST_CONF=$d/pacman.conf
printf '[visionos]\nSigLevel = Required\nServer = https://example.invalid/$arch\nInclude = %s/inc/visionos.conf\n' "$d" > "$TEST_CONF"
_migrate_siglevel 2>/dev/null
[ "$(grep -c '^\[visionos\]' "$TEST_CONF")" = 1 ] \
  && grep -qx 'SigLevel = Optional' "$TEST_CONF"
ok $? "main section before Include wins, no duplicate"

# 9. Include backup cannot be created (.bak is a directory, so
#    the exclusive hardlink backup fails): migration reports
#    failure, Include left byte-identical, fallback prepended to
#    main with a warning naming the Include file.
d=$(case_dir c9); mkdir -p "$d/inc"; chmod 755 "$d/inc"
printf '[visionos]\nSigLevel = Required\nServer = https://example.invalid/$arch\n' > "$d/inc/visionos.conf"
cp "$d/inc/visionos.conf" "$d/inc.orig"
mkdir -p "$d/inc/visionos.conf.visionos.bak"
TEST_CONF=$d/pacman.conf
printf '[options]\nInclude = %s/inc/visionos.conf\n' "$d" > "$TEST_CONF"
_migrate_siglevel 2>"$d/err"
head -2 "$TEST_CONF" | grep -qx 'SigLevel = Optional' \
  && grep -q "$d/inc/visionos.conf" "$d/err" \
  && cmp -s "$d/inc.orig" "$d/inc/visionos.conf"
ok $? "Include backup failure -> prepended Optional fallback + warning"

# 10. Main backup cannot be created (.bak is a directory): the
#     exclusive backup aborts the migration, live config stays
#     byte-identical (no partial/truncating rewrite), warning
#     is emitted instead of silent success.
d=$(case_dir c10); TEST_CONF=$d/pacman.conf
printf '[visionos]\nSigLevel = Required\nServer = https://example.invalid/$arch\n' > "$TEST_CONF"
cp "$TEST_CONF" "$d/orig"
mkdir -p "$TEST_CONF.visionos.bak"
_migrate_siglevel 2>"$d/err"
cmp -s "$d/orig" "$TEST_CONF" && [ -d "$TEST_CONF.visionos.bak" ] \
  && grep -q "$TEST_CONF" "$d/err"
ok $? "main backup failure aborts, config byte-identical + warning"

echo "$pass passed, $fail failed"
[ "$fail" = 0 ]
