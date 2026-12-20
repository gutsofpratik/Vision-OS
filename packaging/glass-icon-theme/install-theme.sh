#!/usr/bin/env bash
# Install MacTahoe icon theme (upstream data files only; upstream
# install.sh is never executed) as MacTahoe / MacTahoe-light /
# MacTahoe-dark under $2, plus org.glassos.* aliases from $3.
# Usage: install-theme.sh <upstream-dir> <icons-dest-dir> <aliases.tsv>
# ONE icon family: MacTahoe app icons + MacTahoe symbolic system
# glyphs (status/actions/devices/places symbolic dirs included).
#
# Variant completeness (Dec 20, 2026, VM "real icons load nahi ho
# rahe"): MacTahoe-light/-dark carry the FULL upstream index.theme
# (Directories/ScaledDirectories/sections verbatim, only Name and
# Inherits rewritten), and every directory that index lists but the
# variant did not recolour-copy is symlinked to the base theme --
# the same shape upstream's own install.sh produces. The old
# truncated variant index (only the recoloured dirs, everything
# else left to Inherits) meant strict resolvers (Qt/KDE/GTK icon
# loaders, gtk-update-icon-cache) saw a dark theme with no
# apps/scalable, places/scalable (bar trash), mimes/scalable etc.
# and fell through to hicolor/breeze letter tiles whenever
# inheritance was not walked (no platform theme, cache built from
# the variant alone, Store/AppStream hicolor-only lookup).
set -euo pipefail
SRC=$1 DEST=$2 ALIASES=$3
mkdir -p "$DEST/MacTahoe" "$DEST/MacTahoe-light" "$DEST/MacTahoe-dark" \
         "$DEST/hicolor/scalable/apps"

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
# Upstream index.theme omits mimes/24 from Directories/
# ScaledDirectories although src/mimes/24 ships (87 icons at the
# pinned commit): unlisted directories are invisible to freedesktop
# lookup, so register it (sections mirror mimes/22 at Size=24).
if [ -d "$DEST/MacTahoe/mimes/24" ] \
   && ! grep -q '^Directories=.*mimes/24' "$DEST/MacTahoe/index.theme"; then
  sed -i 's|^Directories=\(.*mimes/22,\)|Directories=\1mimes/24,|' \
    "$DEST/MacTahoe/index.theme"
  sed -i 's|^ScaledDirectories=\(.*mimes@2x/22,\)|ScaledDirectories=\1mimes@2x/24,|' \
    "$DEST/MacTahoe/index.theme"
  cat >> "$DEST/MacTahoe/index.theme" <<'EOF'

[mimes/24]
Size=24
Context=MimeTypes
Type=Fixed

[mimes@2x/24]
Size=24
Scale=2
Context=MimeTypes
Type=Fixed
EOF
fi
# status/symbolic-budgie is upstream's Budgie-only variant: unlisted
# in index.theme (invisible to lookup) and referenced nowhere in
# Vision OS. Drop the dead directory instead of shipping it.
rm -rf "$DEST/MacTahoe/status/symbolic-budgie"

# --- org.glassos.* aliases: aliases.tsv is the single source of
# truth (20 shipped apps + Installer + Launchpad/AppMenu +
# Downloads + Trash = 25 rows);
# no hard-coded overrides here. Missing target = build failure.
# Each alias lands in TWO places, both symlinks to the same repo
# artwork (no in-house tiles -- those were deleted Dec 19, 2026):
#   MacTahoe/apps/scalable/<alias>.svg   (theme lookup)
#   hicolor/scalable/apps/<alias>.svg    (freedesktop fallback)
# The hicolor alias is load-bearing, not a shortcut: hicolor is
# the one theme every resolver walks (Qt without a platform theme,
# GTK, AppStream/Store stock-icon lookup which searches hicolor
# only, Activity Monitor, foreign desktops). Without it an
# org.glassos.* Icon= resolves only when MacTahoe-dark inheritance
# is walked end to end -- exactly what failed in the VM. ---
while IFS=$'\t' read -r alias target; do
  case "$alias" in ''|'#'*) continue;; esac
  cat=${target%%/*}; name=${target#*/}
  test -e "$DEST/MacTahoe/$cat/scalable/$name.svg" || {
    echo "error: alias target missing: $alias -> $target" >&2; exit 1; }
  ln -sfn "../../$cat/scalable/$name.svg" \
    "$DEST/MacTahoe/apps/scalable/$alias.svg"
  ln -sfn "../../../MacTahoe/apps/scalable/$alias.svg" \
    "$DEST/hicolor/scalable/apps/$alias.svg"
done < "$ALIASES"

# Full variant index.theme from the base one: Directories,
# ScaledDirectories and every per-directory section stay verbatim
# (they describe the merged tree the symlinks below complete);
# only Name and Inherits are rewritten for the variant.
make_variant_index() { # variant-dir-name
  cp "$DEST/MacTahoe/index.theme" "$DEST/$1/index.theme"
  sed -i "s/^Name=.*/Name=$1/" "$DEST/$1/index.theme"
  if grep -q '^Inherits=' "$DEST/$1/index.theme"; then
    sed -i 's/^Inherits=.*/Inherits=MacTahoe,hicolor,breeze/' \
      "$DEST/$1/index.theme"
  else
    sed -i '/^Name=/a Inherits=MacTahoe,hicolor,breeze' \
      "$DEST/$1/index.theme"
  fi
}

# Symlink every index-listed directory the variant does not already
# have to the base theme's copy, so the variant is complete on its
# own (apps/scalable with the org.glassos aliases included) and
# never depends on a resolver walking Inherits. Recoloured dirs
# already copied into the variant are left untouched.
ensure_variant_dirs() { # variant-dir-name
  local variant=$1 spec parent depth rel i
  while IFS= read -r spec; do
    spec=${spec%/}
    [ -n "$spec" ] || continue
    if [ ! -e "$DEST/$variant/$spec" ] && [ -e "$DEST/MacTahoe/$spec" ]; then
      parent=$(dirname "$spec")
      mkdir -p "$DEST/$variant/$parent"
      if [ "$parent" = "." ]; then
        rel="../MacTahoe/$spec"
      else
        depth=$(awk -F/ '{print NF}' <<<"$parent")
        rel=""
        for ((i = 0; i < depth + 1; i++)); do rel="../$rel"; done
        rel="${rel}MacTahoe/$spec"
      fi
      ln -sfn "$rel" "$DEST/$variant/$spec"
    fi
  done < <(sed -n 's/^Directories=//p; s/^ScaledDirectories=//p' \
             "$DEST/$variant/index.theme" | tr ',' '\n')
  # @2x context aliases, same as the base theme / upstream.
  local d
  for d in actions animations apps categories devices emotes emblems \
           mimes places preferences status; do
    if [ -e "$DEST/$variant/$d" ] && [ ! -e "$DEST/$variant/$d@2x" ]; then
      ln -sfn "$d" "$DEST/$variant/$d@2x"
    fi
  done
}

# --- light variant: status icons recoloured dark, rest = base ---
cp "$SRC/COPYING" "$SRC/AUTHORS" "$DEST/MacTahoe-light/"
mkdir -p "$DEST/MacTahoe-light/status"
for d in 16 22 24 32; do
  cp -a --no-preserve=ownership "$SRC/src/status/$d" "$DEST/MacTahoe-light/status/"
  cp -a --no-preserve=ownership "$SRC/links/status/$d/." "$DEST/MacTahoe-light/status/$d/"
  # recolour real files only (symlinks follow their target)
  find "$DEST/MacTahoe-light/status/$d" -type f -name '*.svg' \
    -exec sed -i 's/#f2f2f2/#363636/g' {} +
done
# ensure_variant_dirs symlinks places/scalable (and every other
# listed dir) to the base theme, so the Dock stack fallback files
# (user-trash-dark.svg, user-trash-full-dark.svg,
# folder-download.svg under MacTahoe-light/places/scalable, lane C)
# physically resolve there too -- complete, not a 3-file subset.
make_variant_index MacTahoe-light
ensure_variant_dirs MacTahoe-light

# --- dark variant: symbolic + small icons recoloured light, dark
# trash swapped in (mirrors upstream install logic), rest = base ---
cp "$SRC/COPYING" "$SRC/AUTHORS" "$DEST/MacTahoe-dark/"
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
done
# places/scalable complete (folder, folder-download, user-home,
# ...), not trash alone: copy the whole merged dir, then swap the
# dark trash in under the plain names, upstream-style.
mkdir -p "$DEST/MacTahoe-dark/places/scalable"
cp -a --no-preserve=ownership "$SRC/src/places/scalable/." \
      "$DEST/MacTahoe-dark/places/scalable/"
if [ -d "$SRC/links/places/scalable" ]; then
  cp -a --no-preserve=ownership "$SRC/links/places/scalable/." \
        "$DEST/MacTahoe-dark/places/scalable/"
fi
mv -f "$DEST/MacTahoe-dark/places/scalable/user-trash-dark.svg" \
      "$DEST/MacTahoe-dark/places/scalable/user-trash.svg"
mv -f "$DEST/MacTahoe-dark/places/scalable/user-trash-full-dark.svg" \
      "$DEST/MacTahoe-dark/places/scalable/user-trash-full.svg"
# Dock stack fallback also reads the -dark names + folder-download
# by direct file:// path under MacTahoe-dark/places/scalable
# (shell/qml/Dock.qml); ship them under those exact names too.
for f in user-trash-dark.svg user-trash-full-dark.svg \
         folder-download.svg; do
  cp -a --no-preserve=ownership "$SRC/src/places/scalable/$f" \
    "$DEST/MacTahoe-dark/places/scalable/$f"
done
make_variant_index MacTahoe-dark
ensure_variant_dirs MacTahoe-dark

# System symbols come from MacTahoe symbolic dirs in the base theme.

# No icon-theme.cache in the package: contents must not depend on
# the build environment; the pacman hook regenerates it on install.
echo "installed MacTahoe{,-light,-dark} + org.glassos aliases (theme + hicolor) -> $DEST"
