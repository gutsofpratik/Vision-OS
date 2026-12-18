# KWin / Wayland session + Qt 6/QML shell plan

Mirrors the `glass-os-prototype` space (A1→E chain, Dec 17 2026) in native
code. macOS-first feel; original artwork only.

## Stack

- **Compositor: KWin (Wayland).** Do not write a compositor in v0.1
  (blueprint). KWin gives tiling, overview, blur, per-window rules, and a
  path to a custom SDF-refraction effect (the prototype's lens, done properly
  in the compositor — dual-Kawase blur → SDF bezel displacement → specular →
  dither; original shader, pinned KWin/Qt/NVIDIA versions, RTX 5070 testing).
- **Shell: one Qt 6/QML process** (`glass-shell`, see `../shell/`) as a
  layer-shell client (`layer-shell-qt`): menu bar (top), Dock (bottom),
  launcher, universal search, control centre, notification centre, widgets,
  lock screen. One process = one spring/animation clock, shared glass
  material, interruptible motion like the prototype's A1 feel core.
- **Greeter: SDDM (Wayland)** with autologin for the live user; replaced by
  the Glass lock/login QML once it exists. No copied macOS login look.
- **Audio: PipeWire + WirePlumber. Network: NetworkManager. Bluetooth:
  BlueZ. Power: UPower. Portals: xdg-desktop-portal (+ KDE backend)** for
  file dialogs/screenshot/screen-share permission flows.
- **Apps: Qt 6/QML first-party** (Files first — Finder-like per Pratik's
  Dec 17 correction: unified toolbar, translucent sidebar, quiet views,
  Get Info/Quick Look, power hidden in menus), interim KDE placeholders in
  the ISO are labelled as such in `packages.x86_64`.

## Session flow

1. systemd-boot/syslinux → kernel + archiso initramfs → live root (squashfs
   + cow overlay).
2. `graphical.target` → SDDM → autologin `glass` → `glass.desktop` →
   `/usr/local/bin/glass-session`.
3. `glass-session` exports Wayland env, imports it into the user manager,
   then `exec kwin_wayland --xwayland --exit-with-session=glass-shell`.
   `glass-shell` is packaged via `packaging/glass-shell/PKGBUILD` into a
   local `[glassos]` repo (`scripts/build-local-repo.sh`); `build.sh`
   refuses without it. The bare-KWin fallback remains for safety and
   still says so on stderr — never faked. Shell code exists but has
   **never compiled** (no Qt in sandbox); first Arch build verifies.
4. XWayland on for Wine/legacy X11 apps; native Wayland preferred.

## Shell surfaces (prototype parity checklist)

Menu bar with tracking menus/submenu corridor · Dock (warped-ruler
magnification, fixed plate, stacks, Trash) · launcher · search (apps/files/
actions/clipboard, prefix grammar) · control centre (blue ON, hold-for-
settings in-panel) · notifications (typed, quiet decisions) · widgets
(hide/remove/edit) · lock screen (desktop-style, glyph-glass clock, no
rectangular box — recurring bug, verify on light wallpaper at real DPR) ·
overview/workspaces · tiling with preview + exact restore · clipboard
history + Shelf (appears on drag/Dock only — no desktop pill) · clean
desktop (no stray icons).

Glass material: Clear/Tinted presets + slider, Reduce Transparency /
Increase Contrast / Reduce Motion as separate accessibility overrides;
13px density; Inter + Noto Sans Devanagari + JetBrains Mono (all OFL).
Compositor refraction skeleton now exists at `../effects/kwin-glass/`
(original dual-Kawase → SDF bezel displacement → specular → dither
shaders + per-surface presets + PKGBUILD, never compiled; commented out
of the ISO package list until its Arch/VM checklist passes). Shell
surfaces will request glass roles (dock/menu/search/control-centre/lock)
via a private metadata protocol — `ext-background-effect-v1` is
region-only and insufficient; third parties get honest plain blur.
First-party app packaging: `GLASS_APPS_PACKAGING.md`.

## GPU notes (target PC: i7-14700 + RTX 5070, 1440p)

- Desktop/games: RTX 5070 via `nvidia-open` + `nvidia_drm.modeset=1`,
  GBM backend env in `glass-session`.
- Android (Waydroid): test on Intel iGPU if enabled; NVIDIA proprietary GPU
  acceleration for Waydroid is a known weak point. Software rendering is
  the honest fallback.
- VM testing has neither GPU: session must come up on virtio/llvmpipe.
