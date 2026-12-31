#!/usr/bin/env bash
# Vision OS compatibility verdict — the logic the Store/universal installer
# shows BEFORE install. Usage: compat-check.sh <file> [--json]
# Exit: 0 = lane available, 2 = blocked, 3 = lane not installed, 64 = usage.
# Never installs anything; verdict + exact next command only.
# Mirrors apps/glass-store/src/compatroute.h (unified score/band/
# blockers/alternative/gate model) — keep the table in sync.
set -u
f="${1:-}"; [ -n "$f" ] && { [ -f "$f" ] || [ -d "$f" ]; } || { echo "usage: $0 <file>" >&2; exit 64; }
# Use absolute paths so a leading dash cannot become a tool option.
[[ "$f" == /* ]] || f="$PWD/$f"
name=$(basename -- "$f")
printf -v quoted_file '%q' "$f"
# No dot in the name = no extension (a file literally named "app"
# is not a macOS bundle).
case "$name" in *.*) ext=$(printf '%s' "${name##*.}" | tr 'A-Z' 'a-z');; *) ext="";; esac
magic=""; [ -f "$f" ] && magic=$(head -c 8 "$f" | od -An -tx1 | tr -d ' \n')
alt="-"
have(){ command -v "$1" >/dev/null 2>&1; }
# Same preflight as glass-store/src/waydroidstate.h. Read configuration
# as plain text, never source it. Images must belong to the same setup.
waydroid_initialized(){
  local work=/var/lib/waydroid dir configured="" cfg
  local -a dirs=("$work/images" /etc/waydroid-extra/images /usr/share/waydroid-extra/images)
  cfg=$work/waydroid.cfg
  [[ -f "$cfg" && -d "$work/rootfs" ]] || return 1
  if [[ -r "$cfg" ]]; then
    configured=$(head -c 16384 "$cfg" | awk '
      /^[[:space:]]*\[/ {section = ($0 ~ /^[[:space:]]*\[waydroid\][[:space:]]*$/)}
      section && /^[[:space:]]*images_path[[:space:]]*=/ {
        sub(/^[^=]*=[[:space:]]*/, ""); sub(/[[:space:]]*$/, ""); print "=" $0; exit
      }')
    if [[ -n "$configured" ]]; then
      [[ "$configured" == =/* ]] || return 1
      dirs=("${configured#=}")
    fi
  fi
  for dir in "${dirs[@]}"; do
    [[ ( -b "$dir/system.img" || ( -f "$dir/system.img" && -s "$dir/system.img" ) ) &&
       ( -b "$dir/vendor.img" || ( -f "$dir/vendor.img" && -s "$dir/vendor.img" ) ) ]] && return 0
  done
  return 1
}
# ELF identity vs host (batch803, mirrors elfArchBlocker): echoes a
# refusal reason, or nothing for an executable this host can exec.
# The old check knew only x86_64/aarch64, so RISC-V/LoongArch/PPC64/
# s390/MIPS/ARM binaries and ET_REL object files read as native.
elf_block_reason(){
  local bytes; bytes=$(od -An -tu1 -N 20 "$f" 2>/dev/null)
  # shellcheck disable=SC2086
  set -- $bytes
  [ $# -lt 20 ] && { echo "ELF header is truncated, so there is no program here to run"; return; }
  local class=$5 encoding=$6 type machine host
  if [ "$class" != 1 ] && [ "$class" != 2 ]; then
    echo "ELF header class byte is not valid, so this is not a runnable program"; return
  fi
  case "$encoding" in
    1) type=$(( ${17} + 256 * ${18} )); machine=$(( ${19} + 256 * ${20} ));;
    2) type=$(( ${18} + 256 * ${17} )); machine=$(( ${20} + 256 * ${19} ));;
    *) echo "ELF header encoding byte is not valid, so this is not a runnable program"; return;;
  esac
  if [ "$type" != 2 ] && [ "$type" != 3 ]; then
    echo "ELF is not an executable program (e_type=$type: object file/core dump), nothing to launch"; return
  fi
  host=$(uname -m)
  local runnable=0
  case "$host:$machine" in
    x86_64:62|x86_64:3|aarch64:183|aarch64:40|riscv64:243|loongarch64:258|i386:3|i686:3) runnable=1;;
  esac
  if [ "$runnable" = 1 ] && [ "$encoding" != 1 ]; then
    echo "ELF built for a big-endian variant of this CPU (e_machine=$machine, this machine is $host) — it will not run here"; return
  fi
  [ "$runnable" = 1 ] || echo "ELF built for another CPU architecture (e_machine=$machine, this machine is $host) — it will not run here"
}
lane="unknown"; score=0; verdict="blocked"; reason="unrecognised file type"; cmd="-"; rc=2
case "$(printf '%s' "$name" | tr 'A-Z' 'a-z')" in
  *.pkg.tar|*.pkg.tar.*) ext="pkg.tar" ;;
esac
case "$ext" in
  pkg.tar)
    lane="linux/arch-package"; score=90
    if have pacman; then verdict="installable"; rc=0
      cmd="pkexec pacman -U $quoted_file"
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
    elif have waydroid && ! waydroid_initialized; then
        verdict="lane-missing"; rc=3
        reason="Waydroid needs setup with system and vendor images. Run sudo waydroid init on a Binder-capable host, then waydroid session start"
    elif have waydroid; then verdict="installable"; rc=0
      cmd="waydroid app install $quoted_file   # after: sudo waydroid init && waydroid session start"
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
          app_name=$(printf '%s' "${name%.*}" | LC_ALL=C tr -cs 'A-Za-z0-9._-' '-' | sed 's/^[.]*//')
          prefix="$HOME/.local/share/glass-compat/wine/${app_name:-windows-app}"
          if [ -L "$prefix" ] || { [ -e "$prefix" ] && { [ ! -d "$prefix" ] || [ ! -w "$prefix" ]; }; }; then
            verdict=blocked; score=5; rc=2
            reason="Cannot prepare the Wine prefix. Check folder permissions."
          else
            printf -v cmd 'WINEPREFIX=%q %s %q' "$prefix" "$runner" "$f"
            reason="per-app Wine prefix; some DRM/Adobe/Office features may fail — verdict is a score, not a promise"
          fi
        else verdict="lane-missing"; rc=3; reason="wine not installed (pacman -S wine-staging winetricks)"; fi;;
    esac;;
  appimage)
    lane="linux/appimage"; score=85
    if [ "${magic:0:8}" != "7f454c46" ]; then
      score=5; verdict="blocked"; rc=2
      reason="not an AppImage (no ELF signature) despite the .AppImage name"
    elif [ -n "$(elf_block_reason)" ]; then
      score=5; verdict="blocked"; rc=2
      reason="$(elf_block_reason)"
      alt="download the $(uname -m) build, or the Flatpak/Arch version"
    elif [ "$(od -An -tx1 -j 8 -N 2 "$f" 2>/dev/null | tr -d ' \n')" != "4149" ]; then
      score=65; verdict="blocked"; rc=2
      reason="ELF without the AppImage AI marker — may be a renamed binary; verdict only here, Store may still launch it"
      alt="a Flatpak of the same app adds sandboxing and updates"
    elif [ -e /dev/fuse ] || have fusermount3 || have fusermount; then
      verdict="installable"; rc=0; cmd="chmod +x $quoted_file && $quoted_file"
      reason="needs FUSE (fuse2/fuse3); sandbox permissions vary per AppImage"
    else verdict="lane-missing"; rc=3; reason="no FUSE (pacman -S fuse2 fuse3) or use --appimage-extract"; fi;;
  flatpakref|flatpak)
    lane="linux/flatpak"; score=70; [ "$ext" = flatpak ] && score=90
    if [ "$ext" = flatpakref ]; then
      # Security batch816: the ref names the app AND the remote
      # it installs from; installing adds that remote and never
      # shows sandbox permissions. Parse Name/Url, refuse refs
      # without a plain app id + https remote (http localhost
      # only, no embedded credentials), name both in the verdict.
      ref_name=$(head -c 65536 "$f" | sed -n 's/^Name=//p' | head -n 1 | tr -d '\r')
      ref_url=$(head -c 65536 "$f" | sed -n 's/^Url=//p' | head -n 1 | tr -d '\r')
      ref_ok=1
      head -c 65536 "$f" | grep -q '\[Flatpak Ref\]' || ref_ok=0
      case "$ref_name" in *[!A-Za-z0-9._-]*|.*|*.|'') ref_ok=0;; *.*) ;; *) ref_ok=0;; esac
      case "$ref_url" in
        https://*) ;;
        http://localhost|http://localhost/*|http://localhost:*) ;;
        *) ref_ok=0;;
      esac
      case "$ref_url" in *' '*|*'"'*|*'<'*|*'>'*) ref_ok=0;; esac
      ref_authority=$(printf '%s' "$ref_url" | sed 's|^[a-z]*://||; s|/.*||')
      case "$ref_authority" in ''|*@*) ref_ok=0;; esac
      if [ "$ref_ok" -ne 1 ]; then
        score=5; verdict="blocked"; rc=2
        reason="not a usable Flatpak reference: Name= must be a plain app id and Url= an https remote (http only for localhost, no embedded credentials)"
        alt="get the reference from the app publisher, or add a source you trust and install from Discover"
      elif have flatpak; then verdict="installable"; rc=0
        cmd="flatpak install --user $quoted_file"
        reason="installs $ref_name from remote $ref_url; installing adds that remote (future updates come from it) and sandbox permissions are whatever that remote declares, not shown here"
      else verdict="lane-missing"; rc=3; reason="flatpak not installed"; fi
    elif have flatpak; then verdict="installable"; rc=0
      cmd="flatpak install --user $quoted_file"; reason="sandbox permissions are declared inside the bundle and are not shown here; only install bundles from a publisher you trust"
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
          cmd="darling shell $quoted_file   # experimental, CLI only"
          reason="bare Mach-O command-line tool — the one Darling route; Cocoa/Metal/GUI frameworks will not work"
        else verdict="lane-missing"; rc=3
          reason="bare Mach-O CLI tool, but darling is not installed (AUR-only, experimental, not in ISO) — verdict only, nothing faked"; fi;;
    esac
    if [ "$lane" = unknown ] && [ "${magic:0:8}" = "7f454c46" ]; then
      if [ -n "$(elf_block_reason)" ]; then
        lane="linux/native-elf"; score=5; verdict="blocked"; rc=2
        reason="$(elf_block_reason)"
        alt="download the $(uname -m) build, or the Flatpak/Arch version"
      else lane="linux/native-elf"; score=80; verdict="installable"; rc=0
      cmd="chmod +x $quoted_file && $quoted_file"; reason="native ELF; library deps may still be missing (check with ldd)"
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
