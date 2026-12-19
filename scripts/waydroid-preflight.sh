#!/usr/bin/env bash
# Vision OS Waydroid first-run preflight — read-only, never installs/inits.
# Checks binder, GPU render node, Wayland session, init state; names blockers.
# Exit: 0 ready, 2 blocked (kernel/GPU), 3 lane missing/not initialised.
set -u
fail=0; missing=0
say(){ printf '%-14s %s\n' "$1" "$2"; }
command -v waydroid >/dev/null 2>&1 && say waydroid "$(waydroid --version 2>/dev/null || echo present)" || { say waydroid "MISSING (pacman -S waydroid)"; missing=1; }
if ls /dev/binder /dev/binderfs/binder /dev/hwbinder >/dev/null 2>&1; then say binder "present"
elif grep -qs CONFIG_ANDROID_BINDER_IPC=y "/boot/config-$(uname -r)" 2>/dev/null; then say binder "kernel supports it, module not loaded (modprobe binder_linux)"; missing=1
else say binder "BLOCKED: no binder device/kernel support — Waydroid cannot run on this kernel"; fail=1; fi
if ls /dev/dri/renderD* >/dev/null 2>&1; then say gpu "render node $(ls /dev/dri/renderD* | head -1) (Intel iGPU preferred; NVIDIA proprietary accel unsupported)"
else say gpu "BLOCKED: no /dev/dri/renderD* — software rendering only, expect slow Android"; fail=1; fi
[ -n "${WAYLAND_DISPLAY:-}" ] && say session "Wayland ($WAYLAND_DISPLAY)" || { say session "no WAYLAND_DISPLAY — start from the Vision session"; missing=1; }
if [ -d /var/lib/waydroid/images ] || [ -f /var/lib/waydroid/waydroid.cfg ]; then say init "initialised"
else say init "not initialised — first run: sudo waydroid init (downloads Android image), then waydroid session start"; missing=1; fi
say limits "banking/Play-Integrity apps refuse; some ARM-native games fail on x86"
[ "$fail" = 1 ] && exit 2; [ "$missing" = 1 ] && exit 3; say verdict "ready: waydroid app install <file.apk>"; exit 0
