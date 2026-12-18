#!/usr/bin/env bash
# Verify glass-icon-theme without makepkg/ISO: simulate the package
# install into a temp dest (data copy only) and audit aliases,
# dark/light variants, folders/mimetypes, and .desktop coverage
# for the 20 shipped apps. Exit non-zero on any miss.
set -euo pipefail
cd "$(dirname "$0")/.."
DEST=$(mktemp -d "$PWD/build/tmp/icon-theme-check.XXXXXX")
trap 'rm -rf "$DEST"' EXIT
bash packaging/glass-icon-theme/install-theme.sh \
  assets/icon-theme-src/upstream "$DEST/icons" \
  assets/icon-theme-src/aliases.tsv >/dev/null
fail=0
check() { # path description
  if [ -e "$1" ]; then echo "ok   $2"; else echo "MISS $2 ($1)"; fail=1; fi
}
for t in MacTahoe MacTahoe-light MacTahoe-dark; do
  check "$DEST/icons/$t/index.theme" "$t index.theme"
  check "$DEST/icons/$t/COPYING" "$t COPYING (GPL)"
  check "$DEST/icons/$t/AUTHORS" "$t AUTHORS"
done
# every alias resolves in theme + hicolor
n=0
while IFS=$'\t' read -r alias target; do
  case "$alias" in ''|'#'*) continue;; esac
  n=$((n+1))
  check "$DEST/icons/MacTahoe/apps/scalable/$alias.svg" "alias $alias -> $target"
  check "$DEST/icons/hicolor/scalable/apps/$alias.svg" "hicolor $alias"
done < assets/icon-theme-src/aliases.tsv
echo "aliases: $n (expect 22)"
[ "$n" = 22 ] || fail=1
# shipped .desktop Icon= coverage (20 apps; eliminated apps excluded)
for d in glass-about glass-archive glass-calculator glass-calendar \
         glass-camera glass-clock glass-disks glass-files glass-monitor \
         glass-music glass-notes glass-photos glass-reminders \
         glass-screenshot glass-settings glass-store glass-terminal \
         glass-text glass-translate glass-weather; do
  icon=$(grep -h '^Icon=' apps/$d/data/*.desktop | head -1 | cut -d= -f2)
  check "$DEST/icons/MacTahoe/apps/scalable/$icon.svg" "$d Icon=$icon"
done
# folders / mimetypes / places / status spot checks
for p in places/scalable/folder.svg places/scalable/folder-download.svg \
         places/scalable/user-trash.svg places/scalable/user-home.svg \
         mimes/scalable/text-x-generic.svg \
         mimes/scalable/image-x-generic.svg \
         mimes/scalable/application-pdf.svg \
         devices/scalable/drive-harddisk.svg \
         status/symbolic/network-wireless-symbolic.svg; do
  check "$DEST/icons/MacTahoe/$p" "theme $p"
done
check "$DEST/icons/MacTahoe-dark/places/scalable/user-trash.svg" "dark trash"
# no broken symlinks in the alias layer
broken=$(find "$DEST/icons/MacTahoe/apps/scalable" \
           "$DEST/icons/hicolor" -xtype l | wc -l)
echo "broken alias symlinks: $broken"
[ "$broken" = 0 ] || fail=1
du -sh "$DEST/icons/MacTahoe" "$DEST/icons/MacTahoe-light" \
       "$DEST/icons/MacTahoe-dark" | sed 's/^/size /'
if [ "$fail" = 0 ]; then echo "check-icon-theme: ALL OK"; else
  echo "check-icon-theme: FAILURES above" >&2; exit 1; fi
