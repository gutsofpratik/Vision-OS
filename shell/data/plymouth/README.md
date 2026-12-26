# Vision OS boot animation (Plymouth)

Apple-like boot (Pratik, Dec 26 2026): black background,
centred logo, thin progress bar, **no boot text lines**.
Normal kernel cmdline is `quiet splash loglevel=3
systemd.show_status=false rd.udev.log_level=3
vt.global_cursor_default=0` (installer `safety.h`
`kernelCmdline`, synced to existing installs by the
`glass-shell` scriptlet `_sync_boot_animation`).

## Boot logo — Pratik's white mark (Dec 26 22:22 IST)

**Do not invent/redesign the logo.** `themes/vision/logo.png`
is Pratik's white eye/spiral mark ("This will be our boot
logo"), derived white-on-transparent from his file's
luminance (the mark is ~252-253 grey on 255 white: median
denoise, threshold at the 254 edge-blend level, largest
component, small enclosed JPEG-speckle holes filled, alpha
blurred for clean edges; cropped to the mark with 5% pad,
512x512, aspect preserved). The theme scales it to at most
160px wide (x hiDPI scale, max 2), centred above the bar.
His original is `assets/logo/source/vision-boot-logo-pratik-20261226.jpg`;
the same derived asset is `assets/logo/vision-logo-mono.png`.
Shipping: bump `glass-shell` pkgrel; the scriptlet
regenerates the initramfs, embedding the logo. (Manual
equivalent on an installed system: replace
`/usr/share/plymouth/themes/vision/logo.png`, then
`sudo mkinitcpio -P`.)

The colourful blue/cyan version of the same mark
(`assets/logo/vision-logo.png`, transparent derivation of
`assets/logo/source/vision-logo-color-pratik-20261226.png`)
is the logo in About, first-run hello and everywhere the
logo appears (Pratik, Dec 26 22:23 IST). The installer
stays clean (no logo), the lock screen stays minimal, and
the shutdown/restart dialog must NOT carry the logo
(removed from `shell/qml/SystemDialog.qml`, Dec 26).

## Hidden boot menu

Straight into Vision; no visible menu by default.

- **UEFI (systemd-boot):** `loader.conf` has `timeout 0`
  and `editor no`. Holding a key (e.g. Space) continuously
  while systemd-boot starts reveals the menu, including
  **Vision Recovery**.
- **BIOS (GRUB):** `grub.cfg` has `set timeout=0` +
  `set timeout_style=hidden` (the `GRUB_TIMEOUT=0` /
  `GRUB_TIMEOUT_STYLE=hidden` pair; the file is hand-written,
  not grub-mkconfig output). Holding **Shift** continuously
  from power-on reveals the menu (`keystatus --shift` is the
  only pre-menu key GRUB script can read).
- **F2 / F11 / F12 are firmware keys** (setup / boot-device
  menu). No bootloader can claim them; what they open is the
  firmware's decision, before Vision's bootloader runs.
- **Live ISO:** same contract — systemd-boot `timeout 0`
  (hold a key to reveal live / safe-graphics / Memtest86+),
  syslinux `PROMPT 0` + `TIMEOUT 1` (hold Shift for the
  `boot:` prompt, type `glassos-safe` for verbose).

## Errors are reachable, not hidden

- **Esc during the splash** toggles Plymouth's details
  console (the suppressed boot log).
- **Vision Recovery** (hidden menu) boots verbose: no
  `quiet`/`splash`, `loglevel=7`, `systemd.show_status=true`,
  `nomodeset`, fallback initramfs.
- Password prompts (encrypted disk) are drawn by the theme
  under the progress bar; only status text is suppressed.
