#!/usr/bin/env bash
# Install MacTahoe icon theme (upstream data files only; upstream
# install.sh is never executed) as MacTahoe / MacTahoe-light /
# MacTahoe-dark under $2, plus org.glassos.* aliases from $3.
# Usage: install-theme.sh <upstream-dir> <icons-dest-dir> <aliases.tsv>
# ONE icon family: MacTahoe app icons + MacTahoe symbolic system
# glyphs (status/actions/devices/places symbolic dirs included).
set -euo pipefail
SRC=$1 DEST=$2 ALIASES=$3
mkdir -p "$DEST/MacTahoe" "$DEST/MacTahoe-light" "$DEST/MacTahoe-dark"

# --- base theme: src/ then links/ overlay (symlinks preserved,
# targets are same-directory basenames, valid once merged) ---
cp "$SRC/COPYING" "$SRC/AUTHORS" "$DEST/MacTahoe/"
cp "$SRC/src/index.theme" "$DEST/MacTahoe/index.theme"
for d in actions animations apps categories devices emotes emblems \
         mimes places preferences status; do
  cp -a --no-preserve=ownership "$SRC/src/$d" "$DEST/MacTahoe/"
done
mkdir -p "$DEST/MacTahoe/status"
for d in 16 22 24 32 symbolic; do
  cp -a --no-preserve=ownership "$SRC/src/status/$d" "$DEST/MacTahoe/status/"
done
for d in actions apps categories devices emotes emblems mimes places \
         preferences status; do
  cp -a --no-preserve=ownership "$SRC/links/$d/." "$DEST/MacTahoe/$d/"
done
# @2x directory aliases (index.theme ScaledDirectories)
for d in actions animations apps categories devices emotes emblems \
         mimes places preferences status; do
  ln -sfn "$d" "$DEST/MacTahoe/$d@2x"
done

# --- org.glassos.* aliases: aliases.tsv is the single source of
# truth (20 shipped apps + Launchpad/AppMenu + Downloads + Trash);
# no hard-coded overrides here. Missing target = build failure. ---
while IFS=$'\t' read -r alias target; do
  case "$alias" in ''|'#'*) continue;; esac
  cat=${target%%/*}; name=${target#*/}
  test -e "$DEST/MacTahoe/$cat/scalable/$name.svg" || {
    echo "error: alias target missing: $alias -> $target" >&2; exit 1; }
  ln -sfn "../../$cat/scalable/$name.svg" \
    "$DEST/MacTahoe/apps/scalable/$alias.svg"
  # No hicolor alias: the MacTahoe alias is the only app icon
  # (rejected in-house hicolor tiles were deleted Dec 19, 2026);
  # resolvers must walk theme inheritance, not a hicolor shortcut.
done < "$ALIASES"

# --- Vision originals: overrides/ next to aliases.tsv holds
# original artwork (Store storefront, Activity Monitor traces)
# that replaces the upstream alias target for those two apps
# (orange-box software-manager / near-black system-monitor).
# Real files, not symlinks; light/dark variants inherit them.
OVERRIDES="$(dirname "$ALIASES")/overrides"
if [ -d "$OVERRIDES" ]; then
  (cd "$OVERRIDES" && find . -name '*.svg' -print) |
  while IFS= read -r rel; do
    rel=${rel#./}
    mkdir -p "$DEST/MacTahoe/$(dirname "$rel")"
    rm -f "$DEST/MacTahoe/$rel"
    cp "$OVERRIDES/$rel" "$DEST/MacTahoe/$rel"
  done
fi

# --- light variant: inherits base, status icons recoloured dark ---
cp "$SRC/COPYING" "$SRC/AUTHORS" "$DEST/MacTahoe-light/"
mkdir -p "$DEST/MacTahoe-light/status"
for d in 16 22 24 32; do
  cp -a --no-preserve=ownership "$SRC/src/status/$d" "$DEST/MacTahoe-light/status/"
  cp -a --no-preserve=ownership "$SRC/links/status/$d/." "$DEST/MacTahoe-light/status/$d/"
  # recolour real files only (symlinks follow their target)
  find "$DEST/MacTahoe-light/status/$d" -type f -name '*.svg' \
    -exec sed -i 's/#f2f2f2/#363636/g' {} +
done
cat > "$DEST/MacTahoe-light/index.theme" <<'EOF'
[Icon Theme]
Name=MacTahoe-light
Comment=MacTahoe icon theme, light variant (inherits MacTahoe)
Inherits=MacTahoe,hicolor,breeze
Example=folder
Directories=status/16,status/22,status/24,status/32

[status/16]
Size=16
Context=Status
Type=Fixed

[status/22]
Size=22
Context=Status
Type=Fixed

[status/24]
Size=24
Context=Status
Type=Fixed

[status/32]
Size=32
Context=Status
Type=Scalable
MinSize=32
MaxSize=512
EOF

# --- dark variant: inherits base, symbolic + small icons recoloured
# light, dark trash swapped in (mirrors upstream install logic) ---
cp "$SRC/COPYING" "$SRC/AUTHORS" "$DEST/MacTahoe-dark/"
dirs=""
for spec in actions/16 actions/22 actions/24 actions/32 actions/symbolic \
            apps/16 apps/22 apps/32 apps/symbolic \
            categories/22 categories/symbolic \
            devices/16 devices/22 devices/24 devices/32 devices/symbolic \
            emblems/symbolic mimes/symbolic \
            places/16 places/22 places/24 places/symbolic \
            status/symbolic; do
  [ -d "$SRC/src/$spec" ] || continue
  mkdir -p "$DEST/MacTahoe-dark/$(dirname "$spec")"
  cp -a --no-preserve=ownership "$SRC/src/$spec" "$DEST/MacTahoe-dark/$spec"
  if [ -d "$SRC/links/$spec" ]; then
    cp -a --no-preserve=ownership "$SRC/links/$spec/." "$DEST/MacTahoe-dark/$spec/"
  fi
  find "$DEST/MacTahoe-dark/$spec" -type f -name '*.svg' \
    -exec sed -i 's/#363636/#dedede/g' {} +
  dirs="${dirs:+$dirs,}$spec"
done
mkdir -p "$DEST/MacTahoe-dark/places/scalable"
cp -a --no-preserve=ownership "$SRC/src/places/scalable/user-trash-dark.svg" \
      "$DEST/MacTahoe-dark/places/scalable/user-trash.svg"
cp -a --no-preserve=ownership "$SRC/src/places/scalable/user-trash-full-dark.svg" \
      "$DEST/MacTahoe-dark/places/scalable/user-trash-full.svg"
dirs="$dirs,places/scalable"
{
  echo "[Icon Theme]"
  echo "Name=MacTahoe-dark"
  echo "Comment=MacTahoe icon theme, dark variant (inherits MacTahoe)"
  echo "Inherits=MacTahoe,hicolor,breeze"
  echo "Example=folder"
  echo "Directories=$dirs"
  echo
  # section per directory, sizes from the directory name
  oldifs=$IFS; IFS=,
  for spec in $dirs; do
    size=${spec##*/}; ctx=${spec%%/*}
    case $ctx in
      actions) ctx=Actions;; apps) ctx=Applications;;
      categories) ctx=Categories;; devices) ctx=Devices;;
      emblems) ctx=Emblems;; mimes) ctx=MimeTypes;;
      places) ctx=Places;; status) ctx=Status;;
    esac
    echo "[$spec]"
    if [ "$size" = symbolic ] || [ "$size" = scalable ]; then
      echo "Size=16"; echo "Context=$ctx"
      echo "MinSize=16"; echo "MaxSize=512"; echo "Type=Scalable"
    else
      echo "Size=$size"; echo "Context=$ctx"; echo "Type=Fixed"
    fi
    echo
  done
  IFS=$oldifs
} > "$DEST/MacTahoe-dark/index.theme"

# System symbols come from MacTahoe symbolic dirs in the base theme.

# No icon-theme.cache in the package: contents must not depend on
# the build environment; the pacman hook regenerates it on install.
echo "installed MacTahoe{,-light,-dark} + org.glassos aliases -> $DEST"
