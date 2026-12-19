#!/usr/bin/env bash
# Vision OS compatibility verdict — the logic the Store/universal installer
# shows BEFORE install. Usage: compat-check.sh <file> [--json]
# Exit: 0 = lane available, 2 = blocked, 3 = lane not installed, 64 = usage.
# Never installs anything; verdict + exact next command only.
# Mirrors apps/glass-store/src/compatroute.h (unified score/band/
# blockers/alternative/gate model) — keep the table in sync.
set -u
f="${1:-}"; [ -n "$f" ] && { [ -f "$f" ] || [ -d "$f" ]; } || { echo "usage: $0 <file>" >&2; exit 64; }
name=$(basename "$f")
# No dot in the name = no extension (a file literally named "app"
# is not a macOS bundle).
case "$name" in *.*) ext=$(printf '%s' "${name##*.}" | tr 'A-Z' 'a-z');; *) ext="";; esac
magic=""; [ -f "$f" ] && magic=$(head -c 8 "$f" | od -An -tx1 | tr -d ' \n')
alt="-"
have(){ command -v "$1" >/dev/null 2>&1; }
lane="unknown"; score=0; verdict="blocked"; reason="unrecognised file type"; cmd="-"; rc=2
case "$(printf '%s' "$name" | tr 'A-Z' 'a-z')" in
  *.pkg.tar|*.pkg.tar.*) ext="pkg.tar" ;;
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
      *bank*|*wallet*|*-pay.*|*_pay.*|*pay-*|*payment*)
        score=15; verdict="blocked"; rc=2
        reason="banking/Play-Integrity apps usually refuse Waydroid — do not promise this install";;
      *)
    if [ "${magic:0:8}" != "504b0304" ] && [ "${magic:0:8}" != "504b0506" ]; then
        score=5; verdict="blocked"; rc=2
        reason="not an APK (no ZIP signature) despite the .apk name"
    elif have waydroid && [ ! -e /var/lib/waydroid/images/system.img ]; then
        verdict="lane-missing"; rc=3
        reason="Waydroid installed but not initialised: sudo waydroid init (downloads the Android image), then waydroid session start"
    elif have waydroid; then verdict="installable"; rc=0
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
        if { [ "$ext" = msi ] && [ "$magic" != "d0cf11e0a1b11ae1" ]; } || { [ "$ext" = exe ] && [ "${magic:0:4}" != "4d5a" ]; }; then
          score=5; verdict="blocked"; rc=2
          reason="signature mismatch despite the .$ext name (a real .msi is an OLE compound file, a real .exe starts MZ)"
        elif have wine; then verdict="installable"; rc=0
          # Same prefix root the Store uses (glass-compat/wine/<app>);
          # .msi goes through msiexec, like the Store route.
          if [ "$ext" = msi ]; then runner="wine msiexec /i"; else runner="wine"; fi
          cmd="WINEPREFIX=\"$HOME/.local/share/glass-compat/wine/${name%.*}\" $runner \"$f\""
          reason="per-app Wine prefix; some DRM/Adobe/Office features may fail — verdict is a score, not a promise"
        else verdict="lane-missing"; rc=3; reason="wine not installed (pacman -S wine-staging winetricks)"; fi;;
    esac;;
  appimage)
    lane="linux/appimage"; score=85
    if [ "${magic:0:8}" != "7f454c46" ]; then
      score=5; verdict="blocked"; rc=2
      reason="not an AppImage (no ELF signature) despite the .AppImage name"
    elif [ "$(od -An -tx1 -j 8 -N 2 "$f" 2>/dev/null | tr -d ' \n')" != "4149" ]; then
      score=65; verdict="blocked"; rc=2
      reason="ELF without the AppImage AI marker — may be a renamed binary; verdict only here, Store may still launch it"
      alt="a Flatpak of the same app adds sandboxing and updates"
    elif [ -e /dev/fuse ] || have fusermount3 || have fusermount; then
      verdict="installable"; rc=0; cmd="chmod +x \"$f\" && \"$f\""
      reason="needs FUSE (fuse2/fuse3); sandbox permissions vary per AppImage"
    else verdict="lane-missing"; rc=3; reason="no FUSE (pacman -S fuse2 fuse3) or use --appimage-extract"; fi;;
  flatpakref|flatpak)
    lane="linux/flatpak"; score=95; [ "$ext" = flatpak ] && score=90
    if [ "$ext" = flatpakref ] && ! head -c 1024 "$f" | grep -q '\[Flatpak Ref\]'; then
      score=5; verdict="blocked"; rc=2
      reason="not a Flatpak reference (no [Flatpak Ref] header) despite the .flatpakref name"
    elif have flatpak; then verdict="installable"; rc=0
      cmd="flatpak install --user \"$f\""; reason="sandboxed; check permissions in the dry-run before confirming"
    else verdict="lane-missing"; rc=3; reason="flatpak not installed"; fi;;
  deb|rpm)
    lane="linux/conversion"; score=35; verdict="blocked"; rc=2
    alt="Arch repo, AUR (labelled unsupported) or Flatpak build of this app; AppImage as portable fallback"
    if { [ "$ext" = deb ] && [ "$magic" != "213c617263683e0a" ]; } || { [ "$ext" = rpm ] && [ "${magic:0:8}" != "edabeedb" ]; }; then
      score=5; reason="signature mismatch despite the .$ext name — renaming does not convert a package"
    else
      reason="Vision is Arch-based: .$ext dependencies/scripts target another distro and may not resolve; converting the archive does not convert its dependencies — verdict only, never auto-installed"
    fi;;
  xapk|apks|apkm)
    lane="android/waydroid"; score=15; verdict="blocked"; rc=2
    alt="single universal .apk from the publisher, or an app store inside Waydroid"
    reason="split-APK bundle — Waydroid single-file install cannot apply split APKs";;
  dmg|app|pkg)
    lane="macos/darling-experimental"; score=15; verdict="blocked"; rc=2
    alt="Linux/Flatpak/web version; only a bare Mach-O command-line tool is attempted in the Darling lane"
    case "$ext" in
      app) reason="macOS GUI app bundle — Darling is CLI-only here; modern GUI/Metal, Xcode GUI, Final Cut/Logic do not run. Never routed, no fake GUI promise (Darling AUR-only, not in ISO)";;
      dmg) reason=".dmg is a container (usually a GUI .app Darling cannot run); payload is not mounted/guessed, so nothing is routed from a .dmg";;
      pkg) reason="macOS .pkg installer (GUI app + installer scripts) — not expanded or routed; Darling cannot run either reliably";;
    esac;;
  *)
    case "${magic:0:8}" in
      cffaedfe|feedfacf|cefaedfe|feedface)
        lane="macos/darling-experimental"; score=45
        alt="a native Linux build of the same tool always beats this lane"
        if have darling; then verdict="installable"; rc=0
          cmd="darling shell \"$f\"   # experimental, CLI only"
          reason="bare Mach-O command-line tool — the one Darling route; Cocoa/Metal/GUI frameworks will not work"
        else verdict="lane-missing"; rc=3
          reason="bare Mach-O CLI tool, but darling is not installed (AUR-only, experimental, not in ISO) — verdict only, nothing faked"; fi;;
    esac
    if [ "$lane" = unknown ] && [ "${magic:0:8}" = "7f454c46" ]; then
      # e_machine (LE u16 @18): 62=x86_64, 183=aarch64.
      machine=$(od -An -tu2 -j 18 -N 2 "$f" 2>/dev/null | tr -d ' '); host=$(uname -m)
      if { [ "$machine" = 183 ] && [ "$host" != aarch64 ]; } || { [ "$machine" = 62 ] && [ "$host" != x86_64 ]; }; then
        lane="linux/native-elf"; score=5; verdict="blocked"; rc=2
        reason="ELF built for another CPU architecture (e_machine=$machine, this machine is $host) — it will not run here"
      else lane="linux/native-elf"; score=80; verdict="installable"; rc=0
      cmd="chmod +x \"$f\" && \"$f\""; reason="native ELF; library deps may still be missing (check with ldd)"
      fi
    fi;;
esac
if [ "$score" -ge 85 ]; then band="Excellent"; elif [ "$score" -ge 65 ]; then band="Good";
elif [ "$score" -ge 40 ]; then band="Fair"; elif [ "$score" -ge 20 ]; then band="Poor"; else band="Blocked"; fi
esc(){ printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g' | tr '\n\r\t' '   '; }
if [ "${2:-}" = "--json" ]; then
  printf '{"file":"%s","lane":"%s","score":%s,"band":"%s","verdict":"%s","reason":"%s","alternative":"%s","command":"%s"}\n' \
    "$(esc "$name")" "$lane" "$score" "$band" "$verdict" "$(esc "$reason")" "$(esc "$alt")" "$(esc "$cmd")"
else
  printf 'File:    %s\nLane:    %s\nScore:   %s/100 (%s)\nVerdict: %s\nWhy:     %s\nInstead: %s\nNext:    %s\n' \
    "$name" "$lane" "$score" "$band" "$verdict" "$reason" "$alt" "$cmd"
fi
exit $rc
