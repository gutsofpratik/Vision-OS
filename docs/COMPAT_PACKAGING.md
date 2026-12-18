# Compatibility packaging — exact Arch plan (main integrates)

Verified 2026-12-18 against the archroot sync DBs (`core.db`/`extra.db`,
15,623 pkgs; multilib DB not synced in archroot — multilib names below are
the standard ones already used by the profile, re-verify at integration).
**Correction to COMPATIBILITY.md: `waydroid` is now in Arch `extra`
(1.6.3-1), not AUR-only.** Darling/Bottles/Proton-GE/dxvk-bin remain
AUR/Flatpak-only. No profile edits in this doc — package lines for main.

## 1. Windows lane — Wine/Proton (already in profile, add the gaps)

In profile now: `wine-staging` (extra 11.23-1), `winetricks`
(20260125-2), `steam` (multilib), `gamemode` (1.8.2-3), `mangohud`
(0.8.4-1), `lib32-nvidia-utils`, `lib32-mesa`.

Add (all verified in extra unless noted):
```
wine-gecko wine-mono        # in-prefix Gecko/Mono, avoids first-run downloads
vkd3d                       # extra 2.1-1, D3D12->Vulkan (lib32-vkd3d = multilib)
vulkan-icd-loader           # + lib32-vulkan-icd-loader (multilib)
lib32-gnutls lib32-libpulse lib32-alsa-plugins   # multilib, Wine audio/TLS
gst-plugins-base-libs       # + lib32- variant (multilib), Wine media
cabextract icoutils msitools  # winetricks verbs, .ico extraction, .msi inspect
protontricks                # extra 1.14.1-1, per-game winetricks for Steam/Proton
gamescope                   # extra 3.17.1-1, nested session for games
lutris                      # extra 0.5.23-2, optional launcher (Bottles = Flatpak instead)
```
Proton itself ships **inside Steam** (Steam Play) — no separate package;
Proton-GE is AUR (`proton-ge-custom`) → do not bake in, offer via Store
as a user install into `~/.steam/root/compatibilitytools.d/`. DXVK is
bundled in Proton; standalone Wine prefixes get DXVK via
`winetricks dxvk` (dxvk-bin is AUR — not baked).
Per-app prefix root: `~/.local/share/glass-compat/prefixes/<app>/`
(one prefix per app, never shared; uninstall = delete prefix + .desktop).

## 2. Android lane — Waydroid (NOW installable from extra)

```
waydroid        # extra 1.6.3-1; deps pull lxc, python-gbinder, nftables,
                # dnsmasq, gtk3, pulse-native-provider automatically
```
Setup (first run, needs network for the Android image — do NOT bake the
~1 GB image into the ISO):
```
sudo waydroid init            # downloads system/vendor images
sudo systemctl enable --now waydroid-container
waydroid session start
waydroid app install app.apk
waydroid app list             # feed Dock/search from this
```
Kernel gate (verify on target, not assumed): stock Arch kernel must
provide binder — check `zcat /proc/config.gz | grep BINDER` and
`ls /dev/binder*` after `modprobe binder_linux`. If absent, lane is
blocked with that exact reason; do not ship a custom kernel for v0.1.
Honest blockers: banking/Play-Integrity apps refuse (no certified
device), ARM-native-only games need translation (libhoudini is
proprietary — not shipped), NVIDIA proprietary GPU accel does not work
in the container (see GPU plan).

## 3. macOS lane — Darling (experimental, NOT in ISO)

No `darling`/`darling-bin` in core/extra (verified). AUR-only, large,
and mainly runs CLI tools; modern GUI/Metal/Xcode/Final Cut/Logic do
not run. Decision: **do not package for v0.1**; Store shows the honest
blocked verdict (score 15) via compat-check. Revisit only as an
opt-in user install from a Glass repo, labelled experimental.

## 4. Linux lane — Flatpak/AppImage/native

In profile: `flatpak` (extra 1:1.18.6-1) + Flathub remote.
Add:
```
fuse2 fuse3                 # AppImage runtime (extra, verified)
xdg-desktop-portal xdg-desktop-portal-kde   # file/permission portals under KWin
libappimage                 # extra 1.0.4.5-16, AppImage metadata for Store
appstream                   # catalogue metadata for Store search
```
`.deb`/`.rpm`: no conversion shipped (debtap is AUR, unreliable) —
verdict blocked with "prefer Flatpak/AppImage/native" reason.

## 5. GPU plan — RTX 5070 + Intel iGPU (i7-14700)

Profile already: `nvidia-open`+`nvidia-utils` (extra 620.85.02,
Blackwell open modules), `lib32-nvidia-utils`, `mesa`, `vulkan-intel`,
`vulkan-radeon`, `lib32-mesa`. Add: `lib32-vulkan-intel` (multilib),
`intel-media-driver` (extra 26.3.5-1, iGPU VA-API), `egl-wayland`
(extra, NVIDIA Wayland), `libva-nvidia-driver` (optional).
- Desktop/KWin + Windows games (Wine/Proton/DXVK): **RTX 5070**.
  Per-game: `gamemoderun mangohud %command%` in Steam; force GPU with
  `__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia`.
- Waydroid: **Intel iGPU** (Mesa) — container graphics on NVIDIA
  proprietary fails; requires iGPU enabled in BIOS + a display path.
  If iGPU disabled, Android lane = software rendering, labelled slow.
- Vulkan ICD check on target: `vulkaninfo --summary` must list both
  NVIDIA and Intel; 32-bit: `vulkaninfo32` equivalent via lib32 loader.

## 6. Verdict logic — scripts/compat-check.sh

`compat-check.sh <file> [--json]`, exit 0 installable / 2 blocked /
3 lane-missing. Detects by extension + ELF magic, names the blocker
(kernel anti-cheat list: valorant/vanguard/easyanticheat/battleye/
faceit → score 5 blocked), checks the lane binary actually exists
before saying installable, prints the exact next command. Tested
2026-12-18 on 9 sample files in sandbox: all lanes correctly reported
lane-missing (sandbox has no wine/flatpak/waydroid), valorant blocked,
.deb/.dmg blocked with reasons, ELF installable. Store UI should call
the same logic — one verdict source, no duplicated rules.

## 7. Integration checklist for main

1. Add §1/§4/§5 package lines + `waydroid` to profile; uncomment
   waydroid, keep darling/bottles commented with updated reasons.
2. Update COMPATIBILITY.md Waydroid row: extra, image on first run.
3. First-boot: `flatpak remote-add --if-not-exists flathub …` (exists),
   Waydroid init offered in Store, never forced at boot.
4. VM test: compat-check on samples + one real .exe in a prefix +
   `waydroid init` dry check (binder gate) — GPU claims only on
   Pratik's PC (KVM/USB), never main drive.
