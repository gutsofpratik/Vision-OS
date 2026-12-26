#!/usr/bin/env bash
# Verify glass-icon-theme without makepkg/ISO: simulate the package
# install into a temp dest (data copy only) and audit aliases,
# dark/light variants, folders/mimetypes, and .desktop coverage
# for the 21 shipped apps. Exit non-zero on any miss.
# Upstream tree: $1, else $ICON_THEME_UPSTREAM, else
# assets/icon-theme-src/upstream (pinned 839848b9; absent in a
# fresh clone — fetch it there or pass a pinned checkout).
# aliases.tsv is the single source of truth; every alias lands in
# MacTahoe/apps/scalable AND hicolor/scalable/apps (the fallback
# every resolver walks), and MacTahoe-light/-dark must be complete
# themes: full index.theme, every listed directory present.
set -euo pipefail
cd "$(dirname "$0")/.."
UPSTREAM=${1:-${ICON_THEME_UPSTREAM:-assets/icon-theme-src/upstream}}
if [ ! -d "$UPSTREAM/src" ] || [ ! -d "$UPSTREAM/links" ]; then
  echo "check-icon-theme: upstream tree missing at $UPSTREAM" >&2
  echo "fetch vinceliuice/MacTahoe-icon-theme @839848b9 there, or" >&2
  echo "pass a pinned checkout: scripts/check-icon-theme.sh <dir>" >&2
  exit 2
fi
mkdir -p build/tmp
DEST=$(mktemp -d "$PWD/build/tmp/icon-theme-check.XXXXXX")
trap 'rm -rf "$DEST"' EXIT
bash packaging/glass-icon-theme/install-theme.sh \
  "$UPSTREAM" "$DEST/icons" \
  assets/icon-theme-src/aliases.tsv >/dev/null
fail=0
check() { # path description
  if [ -e "$1" ]; then echo "ok   $2"; else echo "MISS $2 ($1)"; fail=1; fi
}
check_absent() { # path description
  if [ -e "$1" ]; then echo "MISS $2 still present ($1)"; fail=1;
  else echo "ok   $2 absent"; fi
}
for t in MacTahoe MacTahoe-light MacTahoe-dark; do
  check "$DEST/icons/$t/index.theme" "$t index.theme"
  check "$DEST/icons/$t/COPYING" "$t COPYING (GPL)"
  check "$DEST/icons/$t/AUTHORS" "$t AUTHORS"
done
# every alias resolves in the theme; targets are generic apps/*
# (Downloads/Trash keep their correct places/* names)
n=0
while IFS=$'\t' read -r alias target; do
  case "$alias" in ''|'#'*) continue;; esac
  n=$((n+1))
  check "$DEST/icons/MacTahoe/apps/scalable/$alias.svg" "alias $alias -> $target"
  check "$DEST/icons/hicolor/scalable/apps/$alias.svg" "hicolor alias $alias"
  check "$DEST/icons/MacTahoe-dark/apps/scalable/$alias.svg" "dark alias $alias"
  check "$DEST/icons/MacTahoe-light/apps/scalable/$alias.svg" "light alias $alias"
  case "$alias" in
    org.glassos.Downloads|org.glassos.Trash)
      case "$target" in places/*) ;;
        *) echo "MISS $alias target $target is not places/*"; fail=1;; esac;;
    *)
      case "$target" in apps/*) ;;
        *) echo "MISS $alias target $target is not apps/*"; fail=1;; esac;;
  esac
done < assets/icon-theme-src/aliases.tsv
echo "aliases: $n (expect 26)"
[ "$n" = 26 ] || fail=1
# Finder / Apps assertions (Dec 19, 2026 decision): Files is the
# file-manager face, Launchpad/AppMenu the app grid — in the
# table and in the installed symlinks alike.
for spec in "org.glassos.Files apps/file-manager" \
            "org.glassos.Calendar apps/calendar" \
            "org.glassos.Translate apps/gtranslator" \
            "org.glassos.Reminders apps/planner" \
            "org.glassos.Launchpad apps/view-app-grid" \
            "org.glassos.AppMenu apps/view-app-grid"; do
  set -- $spec
  if grep -q "^$1	$2\$" assets/icon-theme-src/aliases.tsv; then
    echo "ok   aliases.tsv $1 -> $2"
  else echo "MISS aliases.tsv $1 -> $2"; fail=1; fi
  link=$(readlink "$DEST/icons/MacTahoe/apps/scalable/$1.svg" || true)
  want="../../${2%%/*}/scalable/${2#*/}.svg"
  if [ "$link" = "$want" ]; then
    echo "ok   installed $1 -> $2"
  else echo "MISS installed $1 -> $link (want $want)"; fail=1; fi
done
# shipped .desktop Icon= coverage (21 apps; eliminated apps excluded),
# metainfo stock icon, and no rejected hicolor tile/PNG left behind
for d in glass-about glass-archive glass-calculator glass-calendar \
         glass-camera glass-clock glass-disks glass-files glass-monitor \
         glass-music glass-notes glass-photos glass-reminders \
         glass-screenshot glass-settings glass-store glass-terminal \
         glass-text glass-translate glass-weather glass-mirror; do
  icon=$(grep -h '^Icon=' apps/$d/data/*.desktop | head -1 | cut -d= -f2)
  check "$DEST/icons/MacTahoe/apps/scalable/$icon.svg" "$d Icon=$icon"
  if grep -q "<icon type=\"stock\">$icon</icon>" apps/$d/data/*.metainfo.xml; then
    echo "ok   $d metainfo stock $icon"
  else echo "MISS $d metainfo stock $icon"; fail=1; fi
  check_absent "apps/$d/data/$icon.svg" "$d hicolor tile"
  check_absent "apps/$d/data/$icon.png" "$d tile PNG"
done
# shell desktop icon resolves through an alias; dead shell icons gone
shell_icon=$(grep -h '^Icon=' shell/data/glass-shell.desktop | cut -d= -f2)
check "$DEST/icons/MacTahoe/apps/scalable/$shell_icon.svg" \
  "glass-shell.desktop Icon=$shell_icon"
check_absent "shell/data/icons" "dead shell/data/icons"
# folders / mimetypes / places / status spot checks
for p in places/scalable/folder.svg places/scalable/folder-download.svg \
         places/scalable/user-trash.svg places/scalable/user-trash-full.svg \
         places/scalable/user-home.svg \
         mimes/scalable/text-x-generic.svg \
         mimes/scalable/image-x-generic.svg \
         mimes/scalable/application-pdf.svg \
         devices/scalable/drive-harddisk.svg \
         status/symbolic/network-wireless-symbolic.svg; do
  check "$DEST/icons/MacTahoe/$p" "theme $p"
done
# MacTahoe symbolic system glyphs ship in the base theme (status/)
for p in status/symbolic/network-wireless-signal-excellent-symbolic.svg \
         status/symbolic/bluetooth-active-symbolic.svg \
         status/symbolic/battery-full-symbolic.svg \
         actions/symbolic/system-search-symbolic.svg; do
  check "$DEST/icons/MacTahoe/$p" "MacTahoe symbolic $p"
done
check_absent "$DEST/icons/Vision" "old Phosphor Vision theme"
check "$DEST/icons/MacTahoe-dark/places/scalable/user-trash.svg" "dark trash"
check "$DEST/icons/MacTahoe-dark/places/scalable/user-trash-full.svg" \
  "dark trash full"
# Store/ActivityMonitor use the MacTahoe repo's own icons
# (Pratik, Dec 20, 2026 — in-house overrides deleted): alias
# symlinks to softwarecenter / utilities-system-monitor.
for spec in "org.glassos.Store ../../apps/scalable/softwarecenter.svg" \
            "org.glassos.ActivityMonitor ../../apps/scalable/utilities-system-monitor.svg"; do
  set -- $spec
  link=$(readlink "$DEST/icons/MacTahoe/apps/scalable/$1.svg" || true)
  if [ "$link" = "$2" ]; then
    echo "ok   installed $1 -> $2 (repo icon)"
  else echo "MISS installed $1 -> $link (want $2)"; fail=1; fi
done
check_absent "$PWD/assets/icon-theme-src/overrides" "in-house icon overrides"
# Dock stack fallback paths (shell/qml/Dock.qml stackIcon/
# stackIconFull read these by file:// under the light/dark theme,
# bypassing inheritance): both variants must physically ship them.
for t in MacTahoe-light MacTahoe-dark; do
  for f in user-trash-dark.svg user-trash-full-dark.svg \
           folder-download.svg; do
    check "$DEST/icons/$t/places/scalable/$f" "$t Dock fallback $f"
  done
done
# mimes/24 ships upstream but is missing from upstream
# index.theme; install-theme.sh registers it. The Budgie-only
# status variant is dropped, never shipped unlisted.
if grep -q '^Directories=.*mimes/24' "$DEST/icons/MacTahoe/index.theme" \
   && grep -q '^ScaledDirectories=.*mimes@2x/24' \
        "$DEST/icons/MacTahoe/index.theme" \
   && grep -q '^\[mimes/24\]' "$DEST/icons/MacTahoe/index.theme" \
   && grep -q '^\[mimes@2x/24\]' "$DEST/icons/MacTahoe/index.theme"; then
  echo "ok   base index.theme registers mimes/24 (+@2x)"
else echo "MISS base index.theme mimes/24 registration"; fail=1; fi
check_absent "$DEST/icons/MacTahoe/status/symbolic-budgie" \
  "unlisted symbolic-budgie dir"
# index.theme Directories vs shipped dirs, both ways, every theme:
# listed-but-absent breaks lookup; shipped-but-unlisted is dead
# weight invisible to freedesktop lookup.
for t in MacTahoe MacTahoe-light MacTahoe-dark; do
  listed=$(grep '^Directories=' "$DEST/icons/$t/index.theme" \
           | cut -d= -f2- | tr ',' '\n')
  for d in $listed; do
    [ -d "$DEST/icons/$t/$d" ] \
      || { echo "MISS $t lists $d but does not ship it"; fail=1; }
    grep -q "^\[$d\]" "$DEST/icons/$t/index.theme" \
      || { echo "MISS $t lists $d with no [$d] section"; fail=1; }
  done
  shipped=$(cd "$DEST/icons/$t" \
            && find . -mindepth 2 -maxdepth 2 -type d \
               | sed 's|^\./||' | sort)
  for d in $shipped; do
    echo "$listed" | grep -qx "$d" \
      || { echo "MISS $t ships unlisted dir $d"; fail=1; }
  done
  echo "ok   $t Directories <-> shipped dirs audit"
done
# no broken symlinks in the alias layer
broken=$(find "$DEST/icons/MacTahoe/apps/scalable" -xtype l | wc -l)
echo "broken alias symlinks: $broken"
[ "$broken" = 0 ] || fail=1
# variant completeness: Name/Inherits rewritten, and every
# Directories/ScaledDirectories entry in each variant index.theme
# exists in that variant (no dependence on Inherits walking).
for t in MacTahoe-light MacTahoe-dark; do
  if grep -qx "Name=$t" "$DEST/icons/$t/index.theme"; then
    echo "ok   $t index Name"
  else echo "MISS $t index Name"; fail=1; fi
  if grep -qx "Inherits=MacTahoe,hicolor,breeze" "$DEST/icons/$t/index.theme"; then
    echo "ok   $t index Inherits"
  else echo "MISS $t index Inherits"; fail=1; fi
  missing=0; listed=0
  while IFS= read -r spec; do
    spec=${spec%/}; [ -n "$spec" ] || continue
    listed=$((listed+1))
    [ -e "$DEST/icons/$t/$spec" ] || { echo "MISS $t listed dir $spec"; missing=$((missing+1)); }
  done < <(sed -n 's/^Directories=//p; s/^ScaledDirectories=//p' \
             "$DEST/icons/$t/index.theme" | tr ',' '\n')
  echo "$t listed dirs: $listed, missing: $missing"
  [ "$missing" = 0 ] && [ "$listed" -gt 4 ] || fail=1
done
# dark places/scalable is complete, not trash alone
for p in folder.svg folder-download.svg user-home.svg user-trash.svg \
         user-trash-full.svg; do
  check "$DEST/icons/MacTahoe-dark/places/scalable/$p" "dark places $p"
  check "$DEST/icons/MacTahoe-light/places/scalable/$p" "light places $p"
done
check "$DEST/icons/MacTahoe-dark/mimes/scalable/text-x-generic.svg" "dark mimes"
check "$DEST/icons/MacTahoe-light/status/symbolic/network-wireless-symbolic.svg" \
  "light status symbolic"
# Dock/Launcher/Search icon names: QA fixtures must use the alias
# targets exactly, and the Dock trash/download fallback must point
# at the base theme (variant places/ paths do not all exist).
for bad in 'apps/scalable/info.svg' 'apps/scalable/file-roller.svg' \
           'apps/scalable/elisa.svg' 'apps/scalable/org.gnome.Notes.svg' \
           'apps/scalable/org.gnome.Loupe.svg' 'apps/scalable/gnome-todo.svg' \
           'apps/scalable/accessories-text-editor.svg' \
           'apps/scalable/accessories-dictionary.svg' \
           'apps/scalable/org.gnome.Weather.svg' \
           'apps/scalable/preferences-system-time.svg' \
           'apps/scalable/calendar-blue-31.svg' \
           'apps/scalable/translator.svg' \
           'apps/scalable/stock_tasks.svg' \
           'apps/scalable/google-calendar.svg' \
           'apps/scalable/google-translate.svg'; do
  if grep -qF "$bad" shell/qml/Launcher.qml shell/qml/SearchOverlay.qml; then
    echo "MISS stale QA fixture icon $bad"; fail=1
  else echo "ok   no stale QA fixture $bad"; fi
done
if grep -qF 'MacTahoe/places/scalable/' shell/qml/Dock.qml; then
  echo "ok   Dock trash/download base-theme fallback"
else echo "MISS Dock trash/download fallback"; fail=1; fi
# no broken symlinks in the hicolor alias layer either
broken=$(find "$DEST/icons/hicolor" -xtype l | wc -l)
echo "broken hicolor symlinks: $broken"
[ "$broken" = 0 ] || fail=1
du -sh "$DEST/icons/MacTahoe" "$DEST/icons/MacTahoe-light" \
       "$DEST/icons/MacTahoe-dark" | sed 's/^/size /'
if [ "$fail" = 0 ]; then echo "check-icon-theme: ALL OK"; else
  echo "check-icon-theme: FAILURES above" >&2; exit 1; fi
