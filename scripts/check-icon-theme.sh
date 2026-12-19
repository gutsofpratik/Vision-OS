#!/usr/bin/env bash
# Verify glass-icon-theme without makepkg/ISO: simulate the package
# install into a temp dest (data copy only) and audit aliases,
# dark/light variants, folders/mimetypes, and .desktop coverage
# for the 20 shipped apps. Exit non-zero on any miss.
# Upstream tree: $1, else $ICON_THEME_UPSTREAM, else
# assets/icon-theme-src/upstream (pinned 839848b9; absent in a
# fresh clone — fetch it there or pass a pinned checkout).
# aliases.tsv is the single source of truth; there is NO hicolor
# alias layer (the MacTahoe alias is the only app icon).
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
  assets/icon-theme-src/aliases.tsv \
  assets/system-icons/phosphor >/dev/null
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
  case "$alias" in
    org.glassos.Downloads|org.glassos.Trash)
      case "$target" in places/*) ;;
        *) echo "MISS $alias target $target is not places/*"; fail=1;; esac;;
    *)
      case "$target" in apps/*) ;;
        *) echo "MISS $alias target $target is not apps/*"; fail=1;; esac;;
  esac
done < assets/icon-theme-src/aliases.tsv
echo "aliases: $n (expect 24)"
[ "$n" = 24 ] || fail=1
# no hicolor alias layer is created any more
check_absent "$DEST/icons/hicolor" "hicolor alias layer"
# Finder / Apps assertions (Dec 19, 2026 decision): Files is the
# file-manager face, Launchpad/AppMenu the app grid — in the
# table and in the installed symlinks alike.
for spec in "org.glassos.Files apps/file-manager" \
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
# shipped .desktop Icon= coverage (20 apps; eliminated apps excluded),
# metainfo stock icon, and no rejected hicolor tile/PNG left behind
for d in glass-about glass-archive glass-calculator glass-calendar \
         glass-camera glass-clock glass-disks glass-files glass-monitor \
         glass-music glass-notes glass-photos glass-reminders \
         glass-screenshot glass-settings glass-store glass-terminal \
         glass-text glass-translate glass-weather; do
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
# Vision symbolic theme (Phosphor): index, licence, currentColor
# recolouring, and the expanded freedesktop coverage
check "$DEST/icons/Vision/index.theme" "Vision index.theme"
check "$DEST/icons/Vision/LICENSE" "Vision LICENSE (MIT)"
for p in status/symbolic/network-wireless-signal-excellent-symbolic.svg \
         status/symbolic/weather-storm-symbolic.svg \
         status/symbolic/weather-snow-symbolic.svg \
         status/symbolic/microphone-sensitivity-muted-symbolic.svg \
         actions/symbolic/document-new-symbolic.svg \
         actions/symbolic/media-record-symbolic.svg \
         devices/symbolic/audio-headphones-symbolic.svg \
         places/symbolic/folder-videos-symbolic.svg \
         categories/symbolic/preferences-system-symbolic.svg \
         apps/symbolic/office-spreadsheet-symbolic.svg; do
  check "$DEST/icons/Vision/$p" "Vision $p"
done
if grep -rq '#ffffff' "$DEST/icons/Vision" --include='*.svg'; then
  echo "MISS Vision symbolic still placeholder-white (want currentColor)"
  fail=1
else echo "ok   Vision symbolic currentColor"; fi
vision_n=$(find "$DEST/icons/Vision" -name '*-symbolic.svg' | wc -l)
echo "Vision symbolic icons: $vision_n (expect >= 100)"
[ "$vision_n" -ge 100 ] || fail=1
check "$DEST/icons/MacTahoe-dark/places/scalable/user-trash.svg" "dark trash"
check "$DEST/icons/MacTahoe-dark/places/scalable/user-trash-full.svg" \
  "dark trash full"
# no broken symlinks in the alias layer
broken=$(find "$DEST/icons/MacTahoe/apps/scalable" -xtype l | wc -l)
echo "broken alias symlinks: $broken"
[ "$broken" = 0 ] || fail=1
du -sh "$DEST/icons/MacTahoe" "$DEST/icons/MacTahoe-light" \
       "$DEST/icons/MacTahoe-dark" | sed 's/^/size /'
if [ "$fail" = 0 ]; then echo "check-icon-theme: ALL OK"; else
  echo "check-icon-theme: FAILURES above" >&2; exit 1; fi
