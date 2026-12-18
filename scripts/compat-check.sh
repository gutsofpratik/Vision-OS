#!/usr/bin/env bash
# Vision OS compatibility verdict — the logic the Store/universal installer
# shows BEFORE install. Usage: compat-check.sh <file> [--json]
# Exit: 0 = lane available, 2 = blocked, 3 = lane not installed, 64 = usage.
# Never installs anything; verdict + exact next command only.
set -u
f="${1:-}"; [ -n "$f" ] && { [ -f "$f" ] || [ -d "$f" ]; } || { echo "usage: $0 <file>" >&2; exit 64; }
name=$(basename "$f"); ext=$(printf '%s' "${name##*.}" | tr 'A-Z' 'a-z')
magic=""; [ -f "$f" ] && magic=$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')
have(){ command -v "$1" >/dev/null 2>&1; }
lane="unknown"; score=0; verdict="blocked"; reason="unrecognised file type"; cmd="-"; rc=2
case "$(printf '%s' "$name" | tr 'A-Z' 'a-z')" in
  *.pkg.tar.*) ext="pkg.tar" ;;
esac
case "$ext" in
  pkg.tar)
    lane="linux/arch-package"; score=90
    if have pacman; then verdict="installable"; rc=0
      cmd="pkexec pacman -U \"$f\""
      reason="native Arch package; only install packages you built or trust, deps must resolve from your repos"
    else verdict="lane-missing"; rc=3; reason="pacman not installed"; fi;;
  apk)
    lane="android/waydroid"; score=70
    case "$(printf '%s' "$name" | tr 'A-Z' 'a-z')" in
      *bank*|*pay*|*wallet*)
        score=15; verdict="blocked"; rc=2
        reason="banking/Play-Integrity apps usually refuse Waydroid — do not promise this install";;
      *)
    if have waydroid; then verdict="installable"; rc=0
      cmd="waydroid app install \"$f\"   # after: sudo waydroid init && waydroid session start"
      reason="runs in Waydroid LXC; banking/Play-Integrity and some ARM-native apps will refuse"
    else verdict="lane-missing"; rc=3; reason="waydroid not installed (pacman -S waydroid; needs binder kernel support)"; fi;;
    esac;;
  exe|msi)
    lane="windows/wine"; score=65
    # Kernel anti-cheat / driver installers: name-based hard blockers.
    case "$(printf '%s' "$name" | tr 'A-Z' 'a-z')" in
      *valorant*|*vanguard*|*easyanticheat*|*battleye*|*faceit*|*kernel*driver*)
        score=5; verdict="blocked"; rc=2
        reason="kernel-level anti-cheat/driver — cannot run under Wine/Proton, do not attempt";;
      *)
        if have wine; then verdict="installable"; rc=0
          cmd="WINEPREFIX=\"\$HOME/.local/share/glass-compat/prefixes/${name%.*}\" wine \"$f\""
          reason="per-app Wine prefix; some DRM/Adobe/Office features may fail — verdict is a score, not a promise"
        else verdict="lane-missing"; rc=3; reason="wine not installed (pacman -S wine-staging winetricks)"; fi;;
    esac;;
  appimage)
    lane="linux/appimage"; score=85
    if [ -e /dev/fuse ] || have fusermount3 || have fusermount; then
      verdict="installable"; rc=0; cmd="chmod +x \"$f\" && \"$f\""
      reason="needs FUSE (fuse2/fuse3); sandbox permissions vary per AppImage"
    else verdict="lane-missing"; rc=3; reason="no FUSE (pacman -S fuse2 fuse3) or use --appimage-extract"; fi;;
  flatpakref|flatpak)
    lane="linux/flatpak"; score=90
    if have flatpak; then verdict="installable"; rc=0
      cmd="flatpak install --user \"$f\""; reason="sandboxed; check permissions in the dry-run before confirming"
    else verdict="lane-missing"; rc=3; reason="flatpak not installed"; fi;;
  deb|rpm)
    lane="linux/conversion"; score=35; verdict="blocked"; rc=2
    reason="dependency conversion is not universal — prefer Flatpak/AppImage/native build of this app";;
  dmg|app|pkg)
    lane="macos/darling-experimental"; score=15; verdict="blocked"; rc=2
    reason="Darling is experimental, CLI tools mainly; modern GUI/Metal apps do not run — not shipped in ISO";;
  *)
    if [ "$magic" = "7f454c46" ]; then lane="linux/native-elf"; score=80; verdict="installable"; rc=0
      cmd="chmod +x \"$f\" && \"$f\""; reason="native ELF; library deps may still be missing (check with ldd)"
    fi;;
esac
esc(){ printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g'; }
if [ "${2:-}" = "--json" ]; then
  printf '{"file":"%s","lane":"%s","score":%s,"verdict":"%s","reason":"%s","command":"%s"}\n' \
    "$(esc "$name")" "$lane" "$score" "$verdict" "$(esc "$reason")" "$(esc "$cmd")"
else
  printf 'File:    %s\nLane:    %s\nScore:   %s/100\nVerdict: %s\nWhy:     %s\nNext:    %s\n' \
    "$name" "$lane" "$score" "$verdict" "$reason" "$cmd"
fi
exit $rc
