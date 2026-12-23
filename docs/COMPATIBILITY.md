# Compatibility lanes — honest limits

One installer, one dock/search/uninstaller; the user never picks the layer.
Double-click detects the file, shows a compatibility verdict **before**
install, creates the right container/prefix. Never claim 100%.

| Input | Lane | In ISO profile? | Honest limit |
|---|---|---|---|
| Arch packages (core/extra) | Native `pacman` | Yes | System-wide, admin authorisation (pkexec); never a partial upgrade |
| AUR packages | yay/paru helper, **labelled unsupported** | Helper not in profile yet | Builds from source — review the PKGBUILD; not supported by Arch or Vision OS |
| Flatpak / AppImage | Flatpak (per-user) / FUSE | Yes: `flatpak` + Flathub remote | AppImage needs FUSE; sandbox permissions vary |
| `.pkg.tar.zst` file | `pkexec pacman -U` | Yes (pacman) | Only packages you built or trust |
| .deb / .rpm | Verdict only, not auto-installed | No | Dependency conversion is not universal — prefer Arch/Flatpak/AppImage |
| .exe / .msi / Steam Windows games | Wine-staging + Proton/DXVK/VKD3D, per-app prefixes | Yes: `wine-staging`, `winetricks`, `steam`, `gamemode`, `mangohud` | Kernel anti-cheat, some DRM, drivers, some Adobe/Office features do not work |
| .apk | Waydroid (Android in LXC) | `waydroid` is in `packages.x86_64`; needs binder kernel support + `waydroid init` | Banking/Play Integrity apps, some ARM-native games, NVIDIA proprietary GPU accel |
| macOS .app / .dmg / .pkg | Darling, **experimental, CLI-only gate** | No — AUR-only, not in ISO | GUI .app never routed; .dmg/.pkg containers verdict-only (payload not mounted/guessed); only a bare Mach-O CLI binary is attempted, and only if `darling` is present. Modern GUI/Metal, Xcode GUI, Final Cut, Logic do not run |
| Web apps | Isolated desktop app wrapper | No (Phase 2/3) | Site-dependent |

Rules carried from the prototype:

- Compatibility score/verdict before install, with the blocker named
  (e.g. kernel anti-cheat = blocked, not "maybe").
- Per-app GPU choice and per-app permissions for Windows/Android apps.
- Android/Windows apps appear in the same Dock and search as native apps.
- No pirated keys/files, no leaked executables, ever. Lanes run software
  the user legitimately has.
- Waydroid graphics on the target PC: Intel iGPU first, RTX 5070 for
  desktop/games (see SESSION_PLAN.md).

## Store + System Update (Dec 18, 2026 — Pratik's order)

`apps/glass-store` is the app surface; Settings → General → Software
Update delegates here.

- **Discover / Categories / search**: real apps from the **Arch
  repositories** (`pacman -Ss` against the sync DBs, repo-labelled
  core/extra/…) merged with **Flatpak** remote search. **AUR** is
  searched only via the `aur:` prefix when a yay/paru helper is
  installed, always labelled unsupported/build-from-source; when no
  helper exists the Store says so instead of faking results.
- **Install / remove / dry-run**: Arch via `pkexec pacman -S --needed`
  / `-R` (no silent dependency cascade), dry-run via `pacman -Sp`
  (dependencies + download size, nothing installed); Flatpak per-user
  with `--dry-run` review, leftover scan (`~/.var/app/<id>`) before
  `--delete-data` uninstall. Exact tool output is shown on failure.
  Catalogue rows carry no invented compatibility score.
- **Updates (Store)**: **all** app updates in one list — Arch
  (`checkupdates`, read-only temp DB; `pacman -Qu` fallback labelled
  possibly-stale) + Flatpak (`remote-ls --user --updates`). Flatpak
  rows update in place; Arch rows route to System Update, because a
  single-package `pacman -S` against a newer sync DB is a partial
  upgrade and can break the system.
- **System Update (Store sidebar)**: **all Arch-related updates** —
  pacman packages plus AUR-helper updates (`yay/paru -Qua`, labelled).
  Check is read-only (never a bare `-Sy`). Apply is **snapshot-first**:
  `snapper -c root create` must succeed before `pacman -Syu
  --noconfirm`, in one pkexec authorisation; without snapper the user
  must explicitly confirm updating with no rollback point. Cancelling
  a pacman transaction from the UI is refused (database corruption
  risk). **No forced reboot** — a restart is only recommended when
  kernel/core libraries changed.
- **Compatibility Centre**: unified routing model
  (`apps/glass-store/src/compatroute.h`, mirrored by
  `scripts/compat-check.sh`, harness `tests/compatroute_test.cpp`):
  lane + score/100 + band (Excellent/Good/Fair/Poor/Blocked) +
  **score factors** (base + signed adjustments summing to the score,
  so the number is auditable) + severity-tagged blockers
  (blocker/warning/info, stable codes) + an honest alternative lane +
  **gate reasons** (every reason Install is disabled, in fix order).
  The button state and `routeFile()` consult the same gate list, so
  the UI can never enable a route the backend refuses. Routing:
  Flatpak files, Arch `.pkg.tar.*`, AppImage (FUSE + arch + type
  marker checked), native ELF (arch-checked), Wine per-app prefix
  (`~/.local/share/glass-compat/wine/<app>`, msi via msiexec — a real
  .msi is an OLE compound file, not MZ), `waydroid app install`,
  bare Mach-O via `darling shell` (experimental). Score < 40 (kernel
  anti-cheat, banking/Play Integrity, wrong-arch ELF/PE/AppImage,
  signature-mismatched renames) and verdict-only types (.deb/.rpm
  with magic check, split-APK bundles, macOS GUI/containers) are
  refused with the blocker named; missing lane tools are named.
  **Darling verdict**: AUR-only, not shipped in the ISO, mainly CLI
  tools — the gate is structural, not score-based: `.app` (GUI by
  definition) and `.dmg`/`.pkg` (unknown payload) are never routed
  and no GUI mac app is ever promised; only a bare Mach-O binary
  routes, only when `darling` is actually installed.
- `scripts/update-check.sh` mirrors the lanes read-only (system / AUR
  / Flatpak / firmware / GPU / snapshots / reboot hint, `--json`,
  `--list`); a failed lane reports `unknown`, never a fake 0.
  `scripts/compat-check.sh <file> [--json]` mirrors the verdict logic.
- Compiles + qmllint 0 + dark/light screenshots (Store + System
  Update) in `apps/glass-store/screenshots/`; ISO integration is the
  main builder's (pkgrel/profile/metapackage). Still missing: AUR
  helper + snapper + pacman-contrib in the profile (builder's call),
  AppStream screenshots/ratings, per-app permissions editor, firmware
  (fwupd) surface in the UI (script covers it), timeshift snapshot
  creation wiring.

- `scripts/waydroid-preflight.sh` (read-only): binder device/kernel, GPU render node (Intel iGPU preferred, NVIDIA proprietary unsupported), Wayland session, init state — exit 0 ready / 2 blocked / 3 lane-missing, blockers named before first `waydroid init`.

## Foreign dialogs + context menus (Dec 23 2026)

- **Decoration**: the kwinrulesrc foreign rule covers normal +
  dialog + utility windows (`types=289`), so file/print/
  permission dialogs and Wine tool windows get the VisionGlass
  titlebar (three traffic lights left), shadow and corners
  instead of the client's own preference; the first-party rule
  covers normal+dialog (`types=33`) so a Vision sheet never
  grows a second server titlebar. Splash/menu/dock/popup types
  stay undecorated.
- **File chooser**: `glass-file-portal` (in glass-files)
  implements `org.freedesktop.impl.portal.FileChooser`;
  glass-portals.conf prefers it with KDE fallback, and Firefox
  is policy-defaulted to the portal file picker, so Save Image
  As / Open / Save show the Vision picker (sidebar places,
  filename field, Cancel/Save mac grammar, inline Replace
  confirm, Esc/Enter). Honest limits: no xdg-foreign transient
  parent, so it is a centred dialog, not a sheet attached to
  the browser window, and the parent is not dimmed by us;
  portal "choices" are not rendered (empty result, app
  defaults apply); MIME filters map common families only.
- **Context menus**: Firefox renders its own right-click menu;
  no KWin/portal surface exists to restyle, and that gap is
  named, not faked. Best available theming ships instead:
  `/etc/xdg/gtk-{3,4}.0/gtk.css` glass menu tokens (14px plate,
  28px rows, accent hover, hairline separators, submenu
  chevron tint, disabled fade, dark + light) governing GTK
  menus/dialogs and the GTK colours Firefox derives from.
- **Wine/Proton + Waydroid chrome**: Wine normal/dialog/utility
  XWayland windows fall under the foreign rule above. Waydroid
  is one host surface -- Android dialogs inside it are rendered
  by Android and cannot take Vision chrome; only the host
  window does. Wine/Waydroid are not in the current package
  closure, so their in-guest proof is owed when the lanes ship.
