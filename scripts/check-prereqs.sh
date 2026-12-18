#!/usr/bin/env bash
# Report whether this machine can build the Vision OS ISO. Read-only.
set -u
fail=0
check() { # name, hint
  if command -v "$1" >/dev/null 2>&1; then
    printf 'OK      %-14s %s\n' "$1" "$(command -v "$1")"
  else
    printf 'MISSING %-14s %s\n' "$1" "$2"; fail=1
  fi
}
echo "Vision OS ISO build prerequisites"
echo "--------------------------------"
if [[ -f /etc/arch-release ]]; then
  echo "OK      host           Arch Linux"
else
  echo "MISSING host           not Arch — mkarchiso needs an Arch host/VM/container"
  fail=1
fi
check mkarchiso  "sudo pacman -S archiso"
check pacman     "Arch package manager (Arch host only)"
check pacstrap   "sudo pacman -S arch-install-scripts"
check xorriso    "sudo pacman -S libisoburn"
check mksquashfs "sudo pacman -S squashfs-tools"
check mkfs.fat   "sudo pacman -S dosfstools"
check mmd        "sudo pacman -S mtools"
avail_gb=$(df -BG --output=avail . | tail -1 | tr -dc '0-9')
if (( avail_gb >= 25 )); then
  echo "OK      disk           ${avail_gb}G free (>=25G)"
else
  echo "MISSING disk           ${avail_gb}G free, need >=25G for work dir + ISO"
  fail=1
fi
if (( EUID == 0 )); then
  echo "OK      root           building as root"
else
  echo "NOTE    root           build.sh needs sudo (mkarchiso requirement)"
fi
echo "--------------------------------"
if (( fail )); then
  echo "RESULT: cannot build here. See README.md prerequisites."
  exit 1
fi
echo "RESULT: ready. Run: sudo ./build.sh"
