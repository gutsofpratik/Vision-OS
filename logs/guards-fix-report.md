# Guards fix report — Dec 26 lane patches (HEAD 30cde99)

Testing-fix lane, no commit/push/QEMU. 6 guard FAILs + srcinfo
drift, each classified code-missing vs check-stale-vs-new-intent.
No security intent weakened; two checks got stronger (D98, D672).

## Per-fail root + fix

### 1. install targets single source — CHECK STALE (legit target)
Root: pinned count 68, file has 69. The addition is `plymouth`
(Dec 26 bootanim): installer mkinitcpio hook
`plymouth block filesystems`, vision theme in glass-shell,
`plymouth` in glass-shell depends + profile packages. Legit.
Fix (scripts/security-guards-test.py): count 68 -> 69 and pin
`"plymouth" in _targets` explicitly so the count cannot drift
silently again. systemd-boot still excluded, grub/efibootmgr
still required, installer still list-free.

### 2. D98 installer BIOS/UEFI no silent black boot — CHECK STALE
Root: check required `"console-mode keep"` in backend.cpp and
`"rw quiet"` absent. Dec 26 bootanim moved
loaderConf/kernelCmdline/grubCfg into safety.h and superseded
"no quiet": normal entry is `quiet splash` with the Plymouth
vision theme, hidden menu, verbose Recovery entry. The old
`rw quiet` absence also passed vacuously (split string literals).
Fix (check only, stronger): console-mode keep pinned in
safety.h, console-mode max banned in BOTH files, exact normal
cmdline `quiet splash loglevel=3 systemd.show_status=false`
pinned TOGETHER WITH `plymouth block filesystems` hook in
backend.cpp (quiet is only allowed with splash installed),
exact Recovery cmdline `loglevel=7 systemd.show_status=true
nomodeset` + `Vision Recovery` entry pinned, hidden menu
`timeout 0` + `set timeout_style=hidden` + `editor no`
(cmdline-editor/root= bypass stays closed) pinned. All
BIOS/UEFI conjuncts (ef02/ef00, grub-install i386-pc,
efibootmgr, Secure Boot refusal, generic initramfs, MBR GRUB
check) unchanged.

### 3. D426 GlassEdge repaint + clamped rim — CHECK STALE
Root: GlassEdge.qml is now an intentional no-op (Dec 26,
Pratik: fake forced refraction border removed; specular rim /
inner glow / bottom shade / corner Canvas arcs all deleted,
component kept for call-site geometry/API: radius + strong).
Fix (check renamed "D426 GlassEdge no painted rim, API-only
no-op"): pins radius/strong API present and NO painted rim
returning — no `Canvas {`, no Rectangle, no requestPaint,
no border./border:, no gradient, no color:.

### 4. D430 ProgressRing — CODE MISSING (Store rework)
Root: component grammar intact; call-site counts dropped
(label: Store.busyLabel 3->2, visible: Store.busy } 2->1).
The Updates-page ring had lost its busyLabel (AT read the
"Downloading" default for any job) and its own visible gate
(spin kept running under a hidden ancestor Row). The new
"Loading apps" ring had the same two defects.
Fix (code, apps/glass-store/qml/Main.qml): Updates ring gets
`label: Store.busyLabel ? Store.busyLabel : qsTr("Working…")`
+ `visible: Store.busy`; Loading ring gets
`label: qsTr("Loading apps…")` +
`visible: Store.loadingResults && win.displayResults.length === 0`.
Check counts restored by code; two conjuncts added pinning the
loading ring's label/visible gate.

### 5. D541 GlassBackdrop F1-F10 — CHECK STALE (one phrase)
Root: every F1-F10 mechanism present (_plateSlow, !Theme._solid,
prefillLayer, effFill centre, min(w,h)/2-1 clamp, DPR, tintT,
Accessible.ignored x7, unknown anchorKind, effectPainting &&
coreSurface, batch682 x16). Only the comment phrase
"keep the painted bitmap" was gone — Dec 26 frozen-frame
grammar replaced it.
Fix (check only): phrase replaced with pins on the new grammar
— "Geometry change NEVER clears painted", "frozen front
bitmap", flip-after-composite
`root.frontMain = canvas === mainA ? 0 : 1`, corner diagonal
content sampling "sampled DIAGONALLY toward the", and
"No stroke, no fringe ghost, no tint" (fake rim stays out).

### 6. D672 store catalog PlainText — CODE MISSING + count stale
Root: PlainText 73/75 Text sinks after the Dec 26 store rework.
Two sinks lost textFormat: AppTile `fallbackInitial`
(catalog-derived initial — AutoText on third-party text) and
the static "Loading apps…" label. Fixed count 87 also stale
(surface shrank).
Fix (code preferred): both sinks get
`textFormat: Text.PlainText` (75/75, store-markup-test 7/7).
Check: `== 87` replaced with equality against the live Text
count (same pattern as D675) + non-zero — stronger: a fixed
count would pass with a new AutoText sink added.

### 7. srcinfo drift — FIXED VIA TOOL
`python3 scripts/check-srcinfo.py --fix`: glass-icon-theme
pkgrel 19->20, glass-store 87->88 in .SRCINFO. Re-check:
45 packages in sync; check-srcinfo-test PASS.

## Verify-script fallout (same lane, stale checks)
- dialog-audit 86/87: required VisionLogo in SystemDialog;
  Dec 26 22:02 IST order removed the logo from the
  shutdown/restart dialog (hello + About only). Check now
  pins VisionLogo ABSENT. 87/87.
- mirror-batch992 12/13: F1 required Keys.onEnterPressed /
  onUpPressed / onDownPressed tokens; the row implements
  Enter/Up/Down in one Keys.onPressed (Qt.Key_* arm/fire,
  auto-repeat/Esc grammar). Tokens updated. 13/13.
- check-compat-chrome: required GTK
  `gtk-decoration-layout=close,minimize,maximize:`; current
  intent is empty layout `gtk-decoration-layout=:` (KWin
  server decoration draws traffic lights, GTK CSD buttons
  would double controls; already pinned in glass-shell
  PKGBUILD + compat-system-level-test). Check updated. OK.

## Verification (final tree)
- security-guards-test.py: all guards pass (896 ok, 0 FAIL)
- check-srcinfo.py: ok, 45 packages in sync
- font-audit-test.py: 75/75, 1793 QML text elements, 0 missing
- dialog-audit-test.py: 87/87
- mirror-test.py: 68/68; mirror-batch992-test.py: 13/13
- check-compat-chrome.sh: OK (glass-shell pkgrel 292)
- check-compat-perf.py: 88 passed, 0 failed
- compat-system-level-test.py: PASS
- store-markup-test.py: 7/7 (75/75 PlainText)
- check-srcinfo-test.py: PASS

## Files changed (7 + this report, uncommitted)
- apps/glass-store/qml/Main.qml (code: PlainText x2, ring label/visible x2)
- scripts/security-guards-test.py (targets, D98, D426, D430 pin, D541, D672)
- scripts/dialog-audit-test.py, scripts/check-compat-chrome.sh,
  apps/glass-mirror/tests/mirror-batch992-test.py (stale checks)
- packaging/glass-icon-theme/.SRCINFO, packaging/glass-store/.SRCINFO (--fix)
