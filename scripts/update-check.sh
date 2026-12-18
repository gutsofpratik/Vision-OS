#!/usr/bin/env bash
# Vision OS update checker — READ-ONLY. Reports pending updates per lane
# (system/pacman, AUR, Flatpak, firmware) + driver/snapshot health.
# Never installs, never syncs the real package DBs (no bare -Sy:
# partial-upgrade risk). checkupdates syncs a TEMP database only.
# Usage: update-check.sh [--json] [--list]
#   --list also prints the pending Arch/AUR package names.
# Exit: 0 = checked (updates may exist), 3 = a lane tool is missing,
#       4 = a lane check FAILED (count unknown, never reported as 0).
set -u
json=0; list=0
for a in "$@"; do case "$a" in --json) json=1;; --list) list=1;; esac; done
have(){ command -v "$1" >/dev/null 2>&1; }
rc=0
sys="unknown"; sys_n=-1; sys_list=""; aur="none"; aur_n=-1; aur_list=""
flat="unknown"; flat_n=-1; fw="unknown"; fw_n=-1
gpu="unknown"; snap="unknown"; reboot="unknown"
count_lines(){ if [ -z "$1" ]; then echo 0; else printf '%s\n' "$1" | grep -c .; fi; }
json_escape(){ printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g' | tr '\n' ' '; }

# System lane: checkupdates (pacman-contrib) uses a temp DB, safe
# read-only. Exit 0 = updates, 2 = none, 1 = error.
if have checkupdates; then
  out=$(checkupdates 2>/dev/null); c=$?
  case $c in
    0) sys_n=$(count_lines "$out"); sys_list="$out";;
    2) sys_n=0;;
    *) sys_n=-1; rc=4;;
  esac
  sys="pacman/checkupdates"
elif have pacman; then
  # Fallback reads the existing sync DB (may be stale — say so).
  # pacman -Qu exits 1 when nothing is pending.
  out=$(pacman -Qu 2>/dev/null); c=$?
  if [ $c -eq 0 ]; then sys_n=$(count_lines "$out"); sys_list="$out"
  elif [ $c -eq 1 ] && [ -z "$out" ]; then sys_n=0
  else sys_n=-1; rc=4; fi
  sys="pacman -Qu (sync DB may be stale; install pacman-contrib)"
else sys="pacman missing"; rc=3; fi

# AUR lane (only when a helper exists; labelled, unsupported upstream).
if have yay; then aur="AUR via yay"
elif have paru; then aur="AUR via paru"; fi
if [ "$aur" != "none" ]; then
  helper=${aur##* }
  out=$("$helper" -Qua 2>/dev/null); c=$?
  if [ $c -eq 0 ]; then aur_n=$(count_lines "$out"); aur_list="$out"
  elif [ $c -eq 1 ] && [ -z "$out" ]; then aur_n=0
  else aur_n=-1; rc=4; fi
fi

# Flatpak lane (per-user installation, matching the Store).
if have flatpak; then
  out=$(flatpak remote-ls --user --updates --columns=application 2>/dev/null); c=$?
  if [ $c -eq 0 ]; then flat_n=$(count_lines "$out"); else flat_n=-1; rc=4; fi
  flat="flatpak"
else flat="flatpak missing"; rc=3; fi

# Firmware lane (LVFS). get-updates exits 2 when none available.
if have fwupdmgr; then
  out=$(fwupdmgr get-updates --no-unreported-check 2>/dev/null); c=$?
  if [ $c -eq 0 ] || [ $c -eq 2 ]; then
    fw_n=$(printf '%s' "$out" | grep -ci 'new version' || true)
  else fw_n=-1; rc=4; fi
  fw="fwupd/LVFS"
else fw="fwupd missing"; rc=3; fi

# GPU/driver health (report only).
if have nvidia-smi; then
  gpu=$(nvidia-smi --query-gpu=name,driver_version --format=csv,noheader 2>/dev/null | head -1)
  [ -z "$gpu" ] && gpu="nvidia-smi present, query failed"
elif have lspci; then
  gpu=$(lspci 2>/dev/null | grep -iE 'vga|3d controller' | head -1 | cut -c1-80)
  [ -z "$gpu" ] && gpu="no GPU found via lspci"
else gpu="lspci missing"; fi

# Snapshot health (rollback safety net for system updates).
if have snapper; then
  n=$(snapper -c root list 2>/dev/null | grep -cE '^[[:space:]]*[0-9]+' || true)
  snap="snapper root config, ${n} snapshots"
elif have timeshift; then
  snap="timeshift present (snapshot creation not wired in Store yet)"; rc=3
else snap="snapper missing (no rollback safety net)"; rc=3; fi

# Reboot hint: pending kernel/core updates, or running kernel modules
# gone after an update. A hint only — reboot is never forced.
if printf '%s\n' "$sys_list" | grep -qE '^(linux|systemd|glibc|nvidia)[^ ]* '; then
  reboot="recommended after updating (kernel/core libraries pending)"
elif ! have pacman; then
  reboot="unknown (not an Arch system)"
elif [ -d "/usr/lib/modules/$(uname -r)" ]; then
  reboot="not required"
else
  reboot="recommended (running kernel modules no longer on disk)"
fi

fmt_n(){ if [ "$1" -lt 0 ]; then echo "unknown"; else echo "$1"; fi; }
aur_disp=$(fmt_n "$aur_n"); [ "$aur" = "none" ] && aur_disp="n/a (no helper)"
if [ "$json" = 1 ]; then
  printf '{"system":{"lane":"%s","pending":%s},"aur":{"lane":"%s","pending":%s},"flatpak":{"lane":"%s","pending":%s},"firmware":{"lane":"%s","pending":%s},"gpu":"%s","snapshots":"%s","reboot":"%s"}\n' \
    "$(json_escape "$sys")" "$sys_n" "$(json_escape "$aur")" "$aur_n" \
    "$(json_escape "$flat")" "$flat_n" "$(json_escape "$fw")" "$fw_n" \
    "$(json_escape "$gpu")" "$(json_escape "$snap")" "$(json_escape "$reboot")"
else
  printf 'System:    %s pending (%s)\nAUR:       %s pending (%s)\nFlatpak:   %s pending (%s)\nFirmware:  %s pending (%s)\nGPU:       %s\nSnapshots: %s\nReboot:    %s\n' \
    "$(fmt_n "$sys_n")" "$sys" "$aur_disp" "$aur" \
    "$(fmt_n "$flat_n")" "$flat" "$(fmt_n "$fw_n")" "$fw" "$gpu" "$snap" "$reboot"
  if [ "$list" = 1 ]; then
    [ -n "$sys_list" ] && { echo "-- Arch pending:"; printf '%s\n' "$sys_list"; }
    [ -n "$aur_list" ] && { echo "-- AUR pending:"; printf '%s\n' "$aur_list"; }
  fi
  echo "Read-only check. Applying updates is a separate confirmed action (snapshot first, no forced reboot)."
fi
exit $rc
