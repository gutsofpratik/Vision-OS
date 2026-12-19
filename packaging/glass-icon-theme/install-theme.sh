#!/usr/bin/env bash
# Install MacTahoe icon theme (upstream data files only; upstream
# install.sh is never executed) as MacTahoe / MacTahoe-light /
# MacTahoe-dark under $2, plus org.glassos.* aliases from $3.
# Usage: install-theme.sh <upstream-dir> <icons-dest-dir> <aliases.tsv> [phosphor-dir]
# Optional phosphor-dir adds the Vision symbolic theme (Phosphor MIT
# system glyphs, Inherits=MacTahoe for app icons): foreign apps get
# Vision system symbols first, MacTahoe app icons as fallback.
set -euo pipefail
SRC=$1 DEST=$2 ALIASES=$3 PHOSPHOR=${4:-}
mkdir -p "$DEST/MacTahoe" "$DEST/MacTahoe-light" "$DEST/MacTahoe-dark"

# --- base theme: src/ then links/ overlay (symlinks preserved,
# targets are same-directory basenames, valid once merged) ---
cp "$SRC/COPYING" "$SRC/AUTHORS" "$DEST/MacTahoe/"
cp "$SRC/src/index.theme" "$DEST/MacTahoe/index.theme"
for d in actions animations apps categories devices emotes emblems \
         mimes places preferences; do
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

# --- Vision symbolic theme: Phosphor bold glyphs under freedesktop
# symbolic names (research docs/LIQUID_GLASS_AND_ICONS_RESEARCH.md
# section 3). Symbolic SVGs use currentColor so GTK/Qt recolour
# them for light/dark; app icons fall through to MacTahoe. ---
if [ -n "$PHOSPHOR" ]; then
  V="$DEST/Vision"
  mkdir -p "$V/status/symbolic" "$V/actions/symbolic" \
           "$V/devices/symbolic" "$V/places/symbolic" \
           "$V/categories/symbolic" "$V/apps/symbolic"
  cp "$PHOSPHOR/LICENSE" "$V/"
  # freedesktop-name:phosphor-glyph (bold weight, 16px register)
  while IFS=: read -r dir name glyph; do
    case "$dir" in ''|'#'*) continue;; esac
    test -f "$PHOSPHOR/bold/$glyph.svg" || {
      echo "error: phosphor glyph missing: $glyph" >&2; exit 1; }
    sed 's/#ffffff/currentColor/g' "$PHOSPHOR/bold/$glyph.svg" \
      > "$V/$dir/symbolic/$name-symbolic.svg"
  done <<'MAP'
status:network-wireless-signal-excellent:wifi-high
status:network-wireless-signal-good:wifi-medium
status:network-wireless-signal-ok:wifi-low
status:network-wireless-signal-none:wifi-none
status:network-wireless-offline:wifi-slash
status:network-wireless-acquiring:wifi-medium
status:bluetooth-active:bluetooth
status:bluetooth-disabled:bluetooth-slash
status:audio-volume-high:speaker-simple-high
status:audio-volume-low:speaker-simple-low
status:audio-volume-muted:speaker-simple-slash
status:battery-full:battery-full
status:battery-good:battery-high
status:battery-low:battery-low
status:battery-caution:battery-warning
status:battery-empty:battery-empty
status:battery-full-charging:battery-charging
status:display-brightness:sun-dim
status:weather-clear:sun
status:weather-overcast:cloud
status:weather-showers:cloud-rain
status:alarm:alarm
status:appointment-soon:clock
status:security-high:shield-check
status:security-medium:shield
status:network-wired:globe
status:network-offline:wifi-slash
status:network-vpn:shield
status:microphone-sensitivity-muted:microphone-slash
status:audio-volume-medium:speaker-simple-low
status:battery-medium:battery-medium
status:battery-full-charged:battery-full
status:weather-clear-night:moon-stars
status:weather-few-clouds:cloud-sun
status:weather-few-clouds-night:moon-stars
status:weather-fog:cloud-fog
status:weather-snow:cloud-snow
status:weather-storm:cloud-lightning
status:weather-windy:wind
status:night-light:moon
status:rotation-locked:lock
status:system-lock-screen:lock
status:software-update-available:download-simple
status:dialog-password:key
actions:system-search:magnifying-glass
actions:edit-copy:copy
actions:edit-paste:clipboard-text
actions:edit-undo:arrow-counter-clockwise
actions:edit-redo:arrow-clockwise
actions:document-save:floppy-disk
actions:document-open:folder
actions:go-previous:caret-left
actions:go-next:caret-right
actions:go-down:caret-down
actions:go-up:caret-up
actions:list-add:plus
actions:list-remove:minus
actions:window-close:x
actions:view-refresh:arrows-clockwise
actions:view-fullscreen:arrows-out
actions:document-send:export
actions:edit-delete:trash
actions:object-select:check
actions:media-playback-start:play
actions:media-playback-pause:pause
actions:media-skip-forward:skip-forward
actions:media-skip-backward:skip-back
actions:media-record:record
actions:view-sidebar:sidebar-simple
actions:open-menu:list
actions:document-properties:sliders-horizontal
actions:document-new:file-plus
actions:document-print:printer
actions:edit-cut:copy
actions:edit-find:magnifying-glass
actions:edit-find-replace:magnifying-glass
actions:go-home:house
actions:view-grid:squares-four
actions:view-list:list
actions:view-sort-ascending:sort-ascending
actions:view-sort-descending:sort-descending
actions:insert-image:image
actions:format-text-bold:pen
actions:mail-send:export
actions:help-about:info
actions:system-log-out:power
actions:system-shutdown:power
actions:zoom-in:plus
actions:zoom-out:minus
actions:window-maximize:arrows-out
actions:window-minimize:minus
actions:object-flip-horizontal:arrows-clockwise
actions:document-revert:arrow-counter-clockwise
devices:camera-photo:camera
devices:camera-video:video-camera
devices:drive-harddisk:hard-drive
devices:printer:printer
devices:input-keyboard:keyboard
devices:input-mouse:mouse
devices:display:monitor
devices:phone:devices
devices:audio-headphones:headphones
devices:audio-input-microphone:microphone
devices:media-removable:usb
devices:drive-optical:disc
places:user-home:house
places:folder:folder
places:user-trash:trash
places:folder-download:download-simple
places:folder-documents:file-text
places:folder-pictures:images
places:folder-music:music-note
places:folder-videos:film-strip
places:folder-open:folder-open
places:user-trash-full:trash
places:network-server:hard-drive
categories:preferences-system:gear
categories:applications-system:wrench
categories:applications-multimedia:music-note
categories:applications-office:note
apps:accessories-calculator:calculator
apps:accessories-text-editor:pen
apps:system-file-manager:folder
apps:preferences-desktop-accessibility:person-arms-spread
apps:system-software-install:download-simple
apps:internet-mail:envelope-simple
apps:multimedia-photo-viewer:images
apps:multimedia-video-player:film-strip
apps:accessories-document-editor:file-text
apps:office-spreadsheet:table
apps:office-presentation:presentation-chart
MAP
  cat > "$V/index.theme" <<'EOF'
[Icon Theme]
Name=Vision
Comment=Vision OS system symbols (Phosphor, MIT); app icons inherit MacTahoe
Inherits=MacTahoe,hicolor,breeze
Example=folder
Directories=status/symbolic,actions/symbolic,devices/symbolic,places/symbolic,categories/symbolic,apps/symbolic

[status/symbolic]
Size=16
Context=Status
MinSize=8
MaxSize=512
Type=Scalable

[actions/symbolic]
Size=16
Context=Actions
MinSize=8
MaxSize=512
Type=Scalable

[devices/symbolic]
Size=16
Context=Devices
MinSize=8
MaxSize=512
Type=Scalable

[places/symbolic]
Size=16
Context=Places
MinSize=8
MaxSize=512
Type=Scalable

[categories/symbolic]
Size=16
Context=Categories
MinSize=8
MaxSize=512
Type=Scalable

[apps/symbolic]
Size=16
Context=Applications
MinSize=8
MaxSize=512
Type=Scalable
EOF
fi

# No icon-theme.cache in the package: contents must not depend on
# the build environment; the pacman hook regenerates it on install.
echo "installed MacTahoe{,-light,-dark} + org.glassos aliases${PHOSPHOR:+ + Vision symbolic} -> $DEST"
