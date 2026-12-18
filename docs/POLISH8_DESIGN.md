# Vision OS — Polish8 Design System / Motion / Alignment (Team 8)

**Date:** 2026-12-18 IST · **Scope:** shared tokens/components only —
`apps/glass-ui` (Theme, motion, controls, sub-dialog family),
`shell/qml/Theme.qml` (token mirror). **No app files edited** (owned by
other teams), **no ISO**. Audit covers the 20 shipped apps + shell.
Canonical grid/motion source: `docs/DESIGN_ALIGNMENT_ALL.md` §1–2.

**Pratik correction honoured:** sub-dialogs (dialog/sheet/popover/menu)
only where needed/appropriate in macOS grammar — this pass provides
tokens + correct motion for the shared components; it does **not**
force sub-dialogs into apps/flows that don't need them.

## 1. What changed (shared layer, inherited by every app)

### Theme tokens (`glass-ui/qml/Theme.qml`, mirrored in shell Theme)
- **Pixel grid:** base 4; spacing `space2/4/6/8/10/12/16/20/22/28`;
  `pageMargin 20`, `formMargin 28`, `sectionGap 22`,
  `sectionHeaderGap 6`, `sidebarWidth 232` (existing) + `sidebarInset 8`,
  `sidebarPad 8`, `sidebarRowRadius 9`, chip `22 r6 glyph 16`,
  `sidebarLabelX 38`, `rowHeight 44`, `rowHeightDetail 48`,
  `rowInset 14`, `chevronSize 13`, `hairlineWidth 1`,
  `specularInset 14`, `toolbarHeight 52` (existing).
- **Radius set (only these on chrome):** `radiusChip 6 · radiusRow 9 ·
  radiusMedia 12 · radiusCard 14 · radiusButton 15 · radiusCapsule 16 ·
  radiusPanel 18 · windowRadius 20`. Anything else = artwork/content
  or a bug to fix in the owning app.
- **Typography:** existing ramp kept (`largeTitle 26, title1 22,
  title2 17, title3 15, fontSize 13, callout 12, subhead 11,
  caption 10`) + `lineHeightBody 1.25 / lineHeightTitle 1.15`.
  No negative tracking (Devanagari matra safety). Literal
  `font.pixelSize` in apps is a bug (display numerals exempt).
- **Control geometry:** toggle 44×26 knob 20, slider h28 track 6
  thumb 20, segmented h32 pill 24, button h30, icon-button 34×28
  glyph 17, group h36, field h32.
- **Motion:** critically damped springs, **no bounce on chrome**
  (`dampingChrome 1.0`); responses `micro .12 / snap .18 / control .24 /
  window .32 / page .42` (ω=2π/R, ~99% settled at R); interruptible —
  retarget preserves value+velocity, jump 0 px by construction;
  `exitFactor 0.65`; `paneMs 200 / paneTravel 12 / subpageTravel 28`;
  `hoverMs 80`, `pressMs 80`, `pressScale 0.98`.
- **Reduce Motion:** spatial travel → 0; `reduceMotionFadeMs 100`
  opacity-only in final geometry; controls commit instantly with
  80 ms colour. Back-compat: `springMs` 320 (0 under RM — spatial
  consumers land final), `fadeMs` **180 → 140** (100 under RM).
- **Sub-dialog tokens:** dialog/sheet enter 320 exit 210, popover
  180/120, menu 140/90, backdrop 180, scale-from .96, radii
  dialog 18 / sheet 14 / popover 14 / menu 14. Exit = 0.65× enter.

### Motion/controls registered in GlassUI
- `Team8Motion.qml` registered in `apps/glass-ui/qml/` + CMake.
  Controls/spring extracted to real types for qmltypes/qmllint
  (cross-file inline components are unresolved by qmllint and the
  segmented delegate heap-crashed under qmlcache on Qt 6.4 —
  verified, then fixed: delegate has zero bindings, `_syncCells`
  sets text/width imperatively): `GlassSpring.qml` (engine),
  `GlassChevron.qml`. `Team8Controls.qml` not shipped.
- **`GlassToggle` / `GlassSlider` / `GlassSegmented` are now the
  Team8 implementations** (same API): every app inherits no-bounce spring
  thumbs/pill, drag 1:1 + flick commit, slider thumb flush at ends
  (was 10 px overflow), segmented equal widths (label weight no
  longer reflows neighbours), keyboard + instant focus ring, RM0.
  No app-file edits needed for this fix.
- `GlassButton`: hover 180→80 ms, press scale .97→.98 token.
  `GlassIconButton`: hover/press/focus-ring/keyboard added (was none).
- **Systemic alignment fixes:** `GroupedSection` header inset to
  label column (+14, was floating left); `SettingsRow` divider
  hairline→`separator`, detail rows 44→48, label/detail elide with
  right constraint (was running under controls); `SidebarItem`
  radius 8→9, one selection language (accent fill + white text,
  was wash+accent text), label x→38, elide; specular inset unified
  14 (`GlassPanel/GlassSidebar/GlassGroup`, was min(radius,18)/14/18).
- **Sub-dialog family** (`GlassDialog/GlassSheet/GlassPopover/
  GlassContextMenu`): enter/exit token pairs (exit faster), RM =
  final geometry + 100 ms fade (scale/slide gated off), radius/font
  tokens. Dialog radius 16→18, scale .94→.96.

### Shell Theme mirror
Shell had **no `reduceMotion`**, no type ramp, different durations.
Added `reduceMotion/reduceTransparency`, type ramp, grid/radius/
motion tokens mirroring GlassUI; durations aligned
(panel 280/220→320/210, pop 180/130→180/120, fade 180→140;
panel/pop = 0 under RM because shell components drive slide+fade
from one token — see Missing). Shell components themselves not
edited (other owners); shell should eventually import GlassUI Theme
and delete the duplicate.

## 2. Audit — 20 shipped apps + shell (2026-12-18, measured)

Counts drift while other teams land files; deviations are durable.
"Off-set radii" = radii outside {0,6,9,12,14,15,16,18,20} (content
geometry like keypads/charts/photo grids may legitimately differ —
chrome must not). Full per-app notes: DESIGN_ALIGNMENT_ALL §6.

| Surface | QML files | Literal font sizes (count, values) | Off-set radii | Motion decls | Hardcoded hex | Literal durations |
|---|---|---|---|---|---|---|
| glass-about | 1 | 9 [12] | [3.0, 7.0] | 18 | 0 | [] |
| glass-archive | 1 | 0 [] | [3.0, 10.0] | 29 | 0 | [] |
| glass-calculator | 1 | 8 [9, 11, 13, 15, 20] | [8.0, 10.0, 13.0, 22.0] | 18 | 15 | [] |
| glass-calendar | 1 | 33 [10, 11, 12, 14, 15, 26] | [1.5, 2.0, 4.0, 4.5, 5.0, 6.5, 7.0, 8.0, 9.5, 10.0, 13.0, 17.0] | 54 | 15 | [] |
| glass-camera | 1 | 1 [96] | [10.0, 30.0, 38.0] | 28 | 1 | [60, 420] |
| glass-clock | 1 | 26 [11, 12, 14, 16, 30, 32, 76, 92] | [7.0, 8.0, 22.0] | 36 | 7 | [] |
| glass-disks | 1 | 2 [9, 24] | [1.5, 4.0, 5.0, 8.0, 17.0] | 22 | 4 | [] |
| glass-files | 9 | 11 [11, 12] | [5.0, 8.0, 17.0] | 30 | 25 | [] |
| glass-monitor | 1 | 1 [16] | [2.0, 3.0, 4.0, 5.0] | 9 | 0 | [] |
| glass-music | 1 | 21 [11, 12, 14, 46] | [8.0, 10.0, 32.0] | 36 | 5 | [] |
| glass-notes | 1 | 3 [14] | [8.0, 10.0] | 20 | 2 | [] |
| glass-photos | 1 | 10 [11, 12, 30] | [8.0] | 35 | 6 | [] |
| glass-reminders | 1 | 7 [12, 14] | [4.0, 4.5, 8.0, 10.0, 11.0, 13.0] | 20 | 19 | [] |
| glass-screenshot | 1 | 1 [40] | [3.5, 10.0, 13.0, 46.0] | 16 | 8 | [] |
| glass-settings | 16 | 2 [12, 15] | [3.5, 4.0, 4.5, 5.0, 7.0, 7.5, 8.0, 10.0, 11.0, 13.0] | 66 | 128 | [] |
| glass-store | 1 | 1 [30] | [3.0, 4.0, 7.0, 10.0, 11.0, 17.0, 22.0, 95.0, 110.0, 170.0] | 12 | 44 | [2600] |
| glass-terminal | 2 | 15 [7, 11, 12, 13, 15] | [3.0, 7.5, 13.0, 17.0, 22.0] | 23 | 45 | [70, 80, 220, 530] |
| glass-text | 2 | 0 [] | [3.5, 4.0, 10.0, 21.0, 23.0] | 18 | 2 | [] |
| glass-translate | 1 | 5 [14, 20] | [10.0] | 27 | 0 | [] |
| glass-weather | 1 | 25 [10, 11, 12, 13, 14, 15, 24, 28, 30, 84] | [2.5, 4.5, 10.0] | 30 | 37 | [] |
| shell | 31 | 114 [10, 11, 12, 13, 14, 16, 17, 18, 22, 24, 26, 96] | [2.0, 3.0, 3.5, 4.0, 5.0, 8.0, 9.5, 10.0, 11.0, 13.0, 17.0, 19.0, 21.0, 22.0, 23.0, 24.0, 32.0] | 175 | 37 | [50, 60, 70, 80, 90, 110, 140, 160, 180, 200, 240, 320, 360, 380, 400, 550] |
| glass-ui | 27 | 5 [9, 16, 20, 24] | [1.0, 2.0, 3.0, 10.0, 11.0, 13.0, 17.0, 19.0, 32.0] | 63 | 12 | [120] |

Reading: shell is least tokenised (114 literal font sizes, 17 off-set
radii, 16 literal durations); Calendar/Clock/Weather/Music carry the
most literal type; Settings is best aligned but has 128 hardcoded hex
(mostly pane artwork/swatches — verify chrome vs content). Archive/
Text already token-clean on type. No shipped app is zero-motion now
(other teams landed motion during polish8); quality of that motion
(spring vs OutCubic literal) is per-app owner work against §1 tokens.

## 3. Verification (2026-12-18, Qt 6.4.2 offscreen, no ISO)
- **Compile:** `cmake -S apps/glass-ui` + build rc 0 (incl.
  Team8Motion/GlassSpring/GlassChevron registration).
- **qmllint 0:** `glass-ui_qmllint` target rc 0, 0 warnings;
  consumer demo `qmllint -I <build> Demo.qml` rc 0.
- **Interrupt:** GlassSpring probe reverse mid-flight:
  `interruptJump=0.000 settled=0.000`.
- **Screenshots** `screenshots/polish8/team8/` dark+light ×
  main/dialog/sheet (6 PNG, visually checked): sidebar accent
  selection, grouped header aligned to label column, detail row 48,
  toggle/slider/segmented, dialog r18, sheet. Segmented crash
  found+fixed during this pass (see above) — retest on target Qt.

## 4. Honest missing / not done
- **App files not fixed** (by design — other owners): literal font
  sizes, off-set radii, hardcoded hex, sidebar widths ≠232,
  literal durations in §2 table remain until each app owner
  tokenises against Theme. Tokens now exist for all of them.
- Shell components still hand-roll slide+fade with one duration
  token (RM therefore 0 = instant, no fade) and literal
  type/radius/durations; needs PanelTransition adoption + split
  spatial/opacity tokens by shell owner. Shell Theme duplicate
  still exists (mirror, not yet `import GlassUI`).
- Pane/tab transitions: `Team8Motion` host + `SelectionPill` are
  registered and ready, but no app was rewired in this pass
  (Settings sidebar 242→232, pane host, pill = Settings owner).
- Sub-dialog adoption per app deliberately **not** forced
  (Pratik correction); only shared component motion/tokens fixed.
- Frame pacing on real hardware (60/120/185 Hz), trackpad flick
  velocity, screen-reader announcements, Devanagari clipping:
  not measured — offscreen Qt only, KVM/PC gate.
- `docs/team8/` originals left in place (other teams may reference);
  coordinator can delete once nothing imports them.
