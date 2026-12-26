# Vision OS — Design Alignment + Motion System (Team 8, all apps + shell)

**Date:** 2026-12-18 IST · **Owner:** Team 8 (animation / smoothness / alignment /
design-system polish) · **Scope:** all 38 `glass-*` apps, `shell/`, `glass-ui`
(read-only audit) · **Deliverables:** `iso/docs/team8/Team8Motion.qml`,
`iso/docs/team8/Team8Controls.qml`, this file, demo screenshots in
`iso/screenshots/apps8/team8/`. No ISO built, no existing file edited.

**Why the components live in `docs/team8/`:** `glass-ui/CMakeLists.txt` lists
`QML_FILES` explicitly — there is **no glob/auto-include**, and Team 8 ownership
is new-files-only (Team 6 owns dialog/window in glass-ui). §9 gives the exact
coordinator wiring to register them. Until then they load as directory types
and are qmllint-clean standalone (see §10 for the exact command + a Qt 6.4
inline-component heap bug every future editor must know about).

**Sources:** `deep-parts/27-animation-sound-haptics.md` (rows 27-A01/A02,
27-C04/C05/C08–C12/C20/C21, RM classes, I2575 protocol),
`deep-parts/08-settings-tree.md` §1 (sidebar 232, column 560–640, groups r12,
rows 38 — reconciled with shipped code in §2), `glass-ui/qml/Theme.qml`
(tokens), measured audit of every app's QML (2026-12-18 ~13:10 IST snapshot;
other teams were landing pane files concurrently, so counts will drift —
the *deviations* are the durable part).

---

## 1. Motion tokens (Team8Motion / Team8Controls)

One spring engine (`Team8Motion.SpringValue`, duplicated verbatim inside
Team8Controls so each file is self-contained pre-registration — coordinator
dedupes on registration, §9):

- **Critically damped, ζ = 1.0, no bounce, no overshoot — ever, on chrome.**
  `dampingRatio` is clamped to ≥ 1 unless a data surface (gauge/chart,
  deep-27 `needle`) explicitly sets `allowOvershoot`.
- **Response R** maps to ω = 2π/R, so a step settles ≈99 % at t = R.
- **Interruptible at any frame:** `setTarget()` touches only the target;
  value + velocity are preserved, so the interrupt-frame jump is **0 px by
  construction** (deep-27 I2575 tolerance is ≤ 0.5 px). Reversing, retargeting
  to a third pane, or spamming 10 switches is one continuous retarget chain —
  nothing queues, nothing sticks, end state is pixel-exact (spring snaps to
  target inside epsilon).
- **Velocity inheritance:** gesture release passes px/s via
  `setTarget(target, velocity)`; flick momentum carries before returning.
- **Input is never delayed:** state commits and the incoming pane/panel is
  `enabled` on frame 1; animation is a cosmetic tail (deep-27 `Y*`).
  Outgoing panes are disabled immediately so they never eat clicks.
- **Reduce Motion** (`Theme.reduceMotion`, read live): spatial travel → 0,
  transitions become a **100 ms opacity fade in final geometry** (RM1);
  controls commit instantly (RM0) with an 80 ms colour fade so the change is
  perceivable. Direct manipulation (thumb drag) still tracks 1:1 — that is
  input, not animation. RM toggled mid-flight shortens in-flight springs to a
  ≤120 ms fade-complete with no new travel initiated (27-R09; the ≤12 px of
  already-started pane travel decelerates rather than snapping — a snap would
  itself be a jump).
- **Transform/opacity only.** Nothing animates layout except `Disclosure`
  height, which is the accordion's point (27-C21). dt is clamped to 33 ms
  (27-X07 spiral guard); substeps ≤ 4 ms keep the fastest token stable.
  Idle springs stop their `FrameAnimation` — 0 repaints at rest.

| Token | R / duration | Used for | Deep-27 row |
|---|---|---|---|
| `micro` | R 0.12 s | press settle, knob stretch, thumb grab scale | C01 |
| `snap` | R 0.18 s | toggle thumb, segmented pill, selection pill, chevron | C04/C08/C20/C21 |
| `control` | R 0.24 s | disclosure, panel morph | C19/C21 |
| `window` | R 0.32 s | window/panel enter (scale .96–.98→1, rise 8 px) | S01/C38 |
| `page` | R 0.42 s | card expand with mass | A04 |
| pane | 200 ms, 12 px | Settings sidebar pane switch, direction-aware | A01 |
| subpage | 200 ms, 28 px | push/pop inside a pane (deeper than pane) | A01 ext. |
| fade | 140 ms | track/label/hover colour | C04/C08 |
| RM fade | 100 ms | Reduce-Motion opacity-only path | RM1 |
| exit | 0.65 × enter | all exits (panel R .32 → .21) | Part 6 rule |

Existing tokens reconciled: `Theme.springMs` 320 ≈ `window`, `Theme.fadeMs`
180 is slower than the 140 colour fade and is currently (mis)used for
everything from sidebar selection to panel colour — see audit §7. Shell
`Theme.qml` has its own `panelInMs 280 / panelOutMs 220 / popInMs 180 /
popOutMs 130` with **no Reduce-Motion handling at all** (shell Theme has no
`reduceMotion` property) — §8.

### Components

**`Team8Motion` (root = pane-transition host).** Children are full-size
panes in sidebar order; do not anchor them or bind `visible/x/opacity` — the
host owns geometry. `show(index, direction)`, `push(index)`, `pop(index)`,
bindable `currentIndex` (direction inferred from index order), `mode:
"pane" | "subpage"`, `transitioning`, `settled(index)`. Each pane has its
own x + opacity spring, which is what makes third-pane retargets and
mid-flight reversals jump-free. Incoming pane stages off-position *before*
first paint when entering from hidden. Search-results swap stays 0 ms
(27-A01) — do not route search through the host.

Inline components (usage `Team8Motion.PanelTransition { … }` etc.):

- **`SpringValue`** — the engine above; `value/target/velocity/response/
  dampingRatio/epsilon/reduceMotion`, `setTarget(t, v?)`, `jumpTo(v)`,
  `step(dt)` (deterministic QA), `settled()`.
- **`PanelTransition`** — popover/panel/sheet/dialog content: enter
  scale .96→1 + rise 8 px + fade, window spring; exit 0.65×, input off
  immediately, visible until settled; reopening mid-close retargets with no
  jump. Caller owns x/y/width/height (anchors welcome); scale/rise apply to
  inner content so they never fight layout. RM1 fade-only.
- **`WindowTransition`** — gentler preset (scale .98) for window content
  enter/exit (27-S01/S03). Wrap the content item; the Window frame itself is
  the compositor's business.
- **`SelectionPill`** — sidebar/tab highlight that slides (27-C20): set
  `targetX/Y/Width/Height`, pill springs there; first placement is exact
  (never slides from 0,0); arrow-key repeat retargets continuously without
  lagging selection. Radius 9 = sidebar row radius.
- **`GlassDisclosure`** (glass-ui, frontend522; dead docs/team8
  Disclosure copy deleted) — accordion (27-C21): height springs at control response,
  content fades + rises 8 px, chevron rotation is caller's binding
  `rotation: progress * 90`. RM: final height frame 1, fade only.

**Superseded (frontend532, testing529 F1):** `docs/team8/Team8Controls.qml`
is deleted — all four controls shipped as the canonical glass-ui
`GlassToggle`/`GlassSlider`/`GlassSegmented`/`GlassChevron` ("formerly
Team8*", polish8) and kept every fix since; do not register or swap to
the Team8 copies. The Team8 bullets below are the historical spec the
Glass controls descend from.

**`Team8Controls.Team8Toggle`** — drop-in for `GlassToggle` (same `on` /
`toggled(bool)`): 44×26, knob 20 inset 3, thumb snap spring, track colour
140 ms (80 RM), knob stretches to 24 while pressed (micro), **drag 1:1 with
flick-velocity commit** (27-C05: >300 px/s beats position), click commits on
release, signal emitted before the spring moves (frame-1 commit; if the
parent declines the write-back the thumb springs home — no stuck state),
keyboard Space/Return, instant focus ring, disabled 0.45 opacity.

**`Team8Controls.Team8Slider`** — drop-in for `GlassSlider` (`from/to/value/
moved`): track 6 r3, thumb 20, **thumb centre inset 10 px so it is flush
with the control edge at min/max** (GlassSlider overflows the row edge by
10 px — audit §7), fill ends at thumb centre, value bubble fades 100/140 ms
with exact text every frame, drag 1:1 exact-under-pointer, **magnetic
detents ±3 px with 6 px break-free hysteresis** (27-C11), keyboard
arrows/PageUp/PageDown/Home/End with 90 ms display tail while the value
commits instantly (27-C12), wheel step, grab scale 1.08 (micro).

**`Team8Controls.Team8Segmented`** — drop-in for `GlassSegmented`
(`options/value/changed`): 32 high r16 capsule, **one sliding pill**
(snap spring) instead of per-segment instant colour, **equal-width segments
by default** so DemiBold label weight can never shift neighbours
(GlassSegmented reflows on every selection — audit §7), pill drag 1:1 with
snap-to-nearest commit (27-C09), keyboard arrows, label opacity 120 ms.
`equalWidths: false` keeps per-label widths (pill width springs too).

**`Team8Controls.Team8Chevron`** — drawn disclosure chevron 13×13, rotates
0→90° snap spring (27-C21), no glyph font, no unicode.

All controls: Tab-focusable, focus ring appears instantly and is never
animated in (27-C02), `Accessible` role/name/state set, RM0 instant commit.

---

## 2. Pixel grid (canonical — measure everything against this)

Base unit **4 px**; half-steps (2/6/10) only where listed. Anything off this
scale in an app is a misalignment unless it is artwork/content geometry
(photo grids, chart bars, keypads).

| Element | Canonical | Notes / current spread |
|---|---|---|
| Window corner radius | 20 | `Theme.windowRadius` ✓ |
| Sidebar | **232 wide + 8 inset**, radius 14, hairline 1 | `Theme.sidebarWidth` 232, deep-08 232. Shipped: Settings 242, Files 240, About/Disks 248, Calendar/Music 216, Camera 300 — §6 |
| Sidebar inner padding | 8 | rows inset 8 from sidebar edge |
| Sidebar row | 30 high, radius 9, spacing 1–2 | `Theme.sidebarRow` 30 ✓; SidebarItem radius 8 ✗ |
| Sidebar icon chip | **22×22, radius 6, glyph 16**, label x = 38 | Settings sidebar ✓; PaneIcon default 26×26 r7 (search results) and 34×34 r9 (Wi-Fi header) are deliberate larger contexts — keep, but glyph must scale (it doesn't: fixed 16 canvas) |
| Sidebar group header | 11 DemiBold muted, left 10, top 14, bottom 4 | Settings ✓ |
| Search capsule | 32 high, radius 16, icon 14 @ left 10, text @ left 30 | Settings ✓ |
| Profile row | 46 high, avatar 42 r21, left pad 6, gap 10 | Settings ✓ |
| Toolbar / pane header | 52 (`Theme.toolbarHeight`), title 15 DemiBold + 11 muted subtitle, left 20 | Settings header block is top-margin 14 + content top 64 — header baseline ≠ toolbar token, §5 |
| Page (content) margin | **28** settings-form panes; **20** app content | Settings panes 28 ✓ (all 9); apps split 20/14/16/24 — §6 |
| Section gap | 22 between grouped sections | Settings ✓×30; apps use 16/18/20/24 |
| Section header | 11 DemiBold muted, 6 above card | GroupedSection ✓ (but header not inset to card label column — §5) |
| Grouped card | radius **14**, fill `Theme.grouped`, no border | GroupedSection ✓; deep-08 said r12 — shipped 14 wins, update deep doc |
| Settings row | **44 high** (single + detail), label/detail left 14, control right 14, hairline inset left 14, full-bleed right | SettingsRow ✓; GeneralPane hand-rolled rows are 42/46/52 ✗ |
| Label column | x = card + 14, 13 px; detail 11 muted, 1 gap | ✓ |
| Value/control column | right edge = card − 14; chevron 13 at right **14** | shipped chevrons at right 12 ✗ (2 px off the control column) |
| Toggle | 44×26 r13, knob 20, inset 3 | Glass/Team8 ✓ |
| Slider | height 28, track 6 r3, thumb 20, centre inset 10 | Team8 ✓; GlassSlider thumb overflows ✗ |
| Segmented | 32 high r16, pill inset 4, pill 24 high r12, label 12 | Glass/Team8 ✓ geometry; motion differs |
| Button | 30 high, radius 15, label 13 DemiBold, pad 15/side | GlassButton ✓ |
| Icon button | 34×28 r14, glyph 17; group capsule 36 high, pad 4 | GlassIconButton/Group ✓ |
| Popup/menu card | radius 14–18, pad 14–20 | spread §6 |
| Hairline | 1 px, `Theme.hairline` for borders, `Theme.separator` for row dividers | SettingsRow uses hairline for divider ✗ (too strong); GeneralPane uses separator ✓ — pick separator for dividers everywhere |
| Spacing scale | 2 · 4 · 6 · 8 · 10 · 12 · 16 · 20 · 22 · 28 | 1/3/5/7/9/14/18/24 in apps = off-grid unless optical |
| Icon glyphs | 13 chevron · 14 search · 16 chip · 17 toolbar | chevron 11 in popup buttons ✗ |

### Typography ramp (Inter, `Theme` tokens — literals are bugs)

| Token | px | Use | Weight |
|---|---|---|---|
| largeTitle | 26 | app hero / About | DemiBold |
| title1 | 22 | pane large title, search results | DemiBold |
| title2 | 17 | sidebar title, account name, hero rows | DemiBold |
| title3 | 15 | pane header title, card titles | DemiBold |
| fontSize | 13 | body, row labels, sidebar rows, buttons | Normal / DemiBold selected |
| callout | 12 | segmented labels, secondary values | Normal |
| subhead | 11 | detail lines, section headers, captions-in-context | Normal / DemiBold headers |
| caption | 10 | badges, timestamps | Normal |

Rules: no literal `font.pixelSize` (audit found 9/10/11/12/13/14/15/16/18/20/
24/26/30/32/42/52/84/96 across apps — display numerals in Clock/Camera/
Weather are content, the rest must tokenise); no negative tracking
(Devanagari matra safety, 27-R18); row heights ≥ 26 for Hindi/Marathi labels;
tabular numerals for values that change live (slider bubble, storage, clock).

---

## 3. Settings — measured alignment audit (the original Team 8 brief)

Settings is the best-aligned app (28 px page margin, 22 section gap, 44 row,
14 card radius are consistent across Appearance/Bluetooth/Displays/Extra/
General/Missing/Sound/Wi-Fi — verified per file). Exact misalignments:

1. **Sidebar 242 ≠ token 232** (`Main.qml:48` vs `Theme.sidebarWidth`,
   deep-08). Content column loses 10 px; every other app that uses 232/240
   will feel different when switching. Fix: 232 (or change the token +
   deep-08 together — one truth).
2. **No pane transition at all.** Panes toggle `visible` instantly
   (`Main.qml` pane stack); sidebar selection colour fades 180 ms but the
   pill does not slide. 27-A01 wants 12 px + fade 200 direction-aware +
   C20 selection slide. Fix: `Team8Motion` host + `SelectionPill` (§9).
3. **Header vs content columns misalign:** back/forward + title at left 20,
   pane content at left 28 — title sits 8 px left of the card column.
   Search results title/rows at 28 ✓, so search and pane headers also
   disagree with each other. Fix: header left 28, or document 20 as the
   toolbar column and move search to match.
4. **Header vertical rhythm off-token:** header top-margin 14, pane top 64,
   pane column y 6 → first card at 70; `Theme.toolbarHeight` 52 unused.
   Traffic lights top 14 in sidebar vs header title baseline — check
   optically after any change.
5. **Chevron column 2 px off:** row chevrons at right-margin 12
   (General/Extra/Sound) vs control column right 14; search-result chevron
   also 12, its icon chip left 8 / label left 44 vs sidebar chip left 6 /
   label left 38 (chip 26 vs 22 explains label, not chevron).
6. **GeneralPane hand-rolled rows:** info row min-height 42, nav row 46,
   update row 52 vs SettingsRow 44 — three row heights in one card stack;
   its divider uses `Theme.separator` while SettingsRow uses
   `Theme.hairline` (visible strength difference between panes).
7. **GroupedSection header not inset:** header text at card x + 0, row labels
   at card x + 14 — headers float 14 px left of the label column
   (macOS insets headers to the label column). Fix in glass-ui (Team 6 /
   coordinator): header left-padding 14. Affects every app using it
   (Settings ×70, Reminders ×5, Store ×2).
8. **SettingsRow detail rows are still 44** — 13 + 1 + 11 fits, but with
   Devanagari line height it will clip (27-R18 wants 26–28 px label rows;
   detail rows should grow to 48). Row label has no right constraint —
   long labels run under the control.
9. **Literal font sizes:** pane title 15 (`Main.qml:181`, = title3 token),
   BackendError 12 (= callout). Tokenise.
10. **Card radius spread inside Settings:** grouped 14, preview cards 12
    (Appearance 168×108, Displays 196×118, Wallpaper 172×104, General
    210×76), BackendError 12, password card 18, sidebar rows 9, search
    results 10, popup buttons 14 (28 high — button token is 30). Preview
    cards at 12 vs grouped 14 reads as two systems; unify previews to 14
    or document 12 as the media-card radius everywhere (Files/Photos use
    12 too — that is actually a consistent media radius; write it down).
11. **Swatch rows:** accent/folder swatches 24×24 spacing 9 (off-scale;
    8 or 10), accent radius 12 (circle) vs folder radius 7 — same row
    height, different corner language; appearance card label dot 15 r7.5.
12. **Wi-Fi header card:** icon 34 @ left 14/top 14, text left 60/top 12 —
    text top 2 px above icon top; right margin 76 reserved for toggle
    (toggle is 44 + 14 = 58; 18 px dead space). Height 74 vs General hero
    rows (56 icon, no card) — two hero patterns.
13. **ExtraPanes hero rows** (Users/Privacy/etc.): 56×56 r14 icon, gap 16,
    title2 + 13 — consistent ×5 ✓, but General hero icon glyph 30 vs Extra
    glyph 28 inside the same 56 box.
14. **Storage bar** height 14 r7, legend dots 9 r4.5, spacing 16/6 — fine
    alone, but bar left/right 14 inside a card whose rows also inset 14 ✓.
15. **Password card** radius 18 pad 20, label column width 170, field
    260×28 r8 — field height 28 vs button 30 vs popup button 28: three
    control heights in one pane.
16. **Motion:** only 1 `Behavior` in all of Settings (sidebar colour);
    68 toggles / 11 sliders / 6 segmented are the glass-ui versions
    (toggle thumb 180 OutCubic ✓-ish, slider thumb overflows, segmented
    pill teleports + reflows). Swap to Team8 controls (§9) — same API.
17. `PlaceholderPane` is dead code (`visible: false` permanently) and
    `PaneIcon` glyph canvas is fixed 16 px at chip sizes 22/26/34 —
    glyph-to-chip ratio changes per context.

## 4. glass-ui (read-only audit — fixes for coordinator/Team 6)

- `Theme.sidebarWidth 232` unused by Settings (242) and most apps;
  `toolbarHeight 52`, `margin 20`, `radius 18`, `radiusSmall 10` largely
  unused — apps hardcode. Either enforce or delete tokens.
- `GlassToggle`: thumb animates, but no drag/flick, no keyboard, no focus
  ring, click-only. `GlassSlider`: thumb overflows ends by 10, bubble is
  bare text (no capsule), no detents/keyboard/wheel, fill starts at x=0
  under the thumb. `GlassSegmented`: selected pill teleports, label weight
  change reflows neighbours, no drag/keyboard. → Team8Controls replace all
  three (same API).
- `SettingsRow` divider `Theme.hairline` (should be `separator`); label
  unconstrained width; fixed 44 height with detail.
- `GroupedSection` header inset 0 vs label column 14 (above).
- `SidebarItem` radius 8 vs Settings sidebar row radius 9; selected colour
  is `sidebarSelection` wash + accent text, while Settings uses full accent
  fill + white text — two selection languages. Pick one (Settings accent
  fill + sliding pill is the macOS-designer bar).
- `GlassButton`/`GlassIconButton`/`GlassGroup`: hover colour fades 180 ms
  (should be 80, 27-C02), no press scale (27-C01 .98/80 ms), focus ring
  animates border width 1→2 (layout-adjacent; ring should be instant
  overlay). `GlassPanel` specular inset `min(radius,18)` vs sidebar fixed
  14 — specular line lengths differ per surface.
- Literal font sizes in glass-ui itself: segmented 12, slider bubble 11,
  SettingsRow detail 11, GroupedSection header 11 — all have tokens.
- Motion: 20 Behaviors, 18× `fadeMs`, 2× `springMs`, all OutCubic —
  no spring physics, no velocity, no interrupt contract. Team8Motion is
  the replacement engine; `Theme.fadeMs/springMs` should eventually be
  redefined in terms of §1 tokens (and shell Theme needs `reduceMotion`).

## 5. Shell audit

Shell is the most animated surface (29 Behaviors, 34 animations) and the
least tokenised: **zero `Theme.*` font-size tokens** (literals 13×20, 11×16,
12×15, 14/15/16/18/20), durations literal (180×3, 90×3, 220×2, 50/60/70/80/
200/450), easing OutCubic ×21, radius spread 4/6/10/12/13/16/17/18/20,
spacing 1/2/4/6/8/10/12/14/16, margins 4–26 with no page column.
Shell `Theme.qml` duplicates glass-ui Theme with different values
(`glass` alpha, `card` vs `grouped`, `highlight`, no `reduceMotion`,
no type ramp, no sidebar/toolbar tokens) — **two design systems**.
Fix path: shell imports GlassUI Theme (already noted in glass-ui Theme
header), durations map to §1 (panel 280→window R.32 enter / .21 exit is
close; pop 180/130 ≈ snap/exit ✓), SelectionPill pattern for launcher/
control-centre selection, PanelTransition for ControlCentre/Launcher/
NotificationCentre/SearchOverlay/WidgetsPanel (all currently hand-rolled
slide+fade with literal durations), ToggleTile/SliderLike should become
Team8Toggle/Team8Slider geometry (tile size may stay, thumb physics must
match). Dock magnification, menu tracking, banner springs are shell-owned
physics (deep-27 §1) — out of Team 8 scope, but they must honour the same
RM contract once shell Theme gains `reduceMotion`.

## 6. Per-app alignment audit (exact deviations from §2)

Window sizes are content-driven and mostly fine; flagged only where they
break the grid family (960×640 / 1024–1120×680–760). "Motion: none" = zero
Behaviors/animations in the app — every state change teleports.

| App | Sidebar / margins | Exact misalignments |
|---|---|---|
| glass-about | sidebar 248, margins 24/14/8 | literal 12 px ×9; radius 3/7/14; top margins 10/14/16/52; motion: 1 fade |
| glass-archive | margins 20, label col 42 | heights 30/32/36 mixed in one list; radius 3/14/18; segmented ×3 teleports |
| glass-books | 220 sidebar, margins 14/84 | literal 14/15; radius 0 cards; motion: none |
| glass-browser | margins 14/20/84 | literal 12×4/13/15, no Theme font tokens; toolbar 54; motion: none |
| glass-calculator | 268×452 window | radius 7/8/10/12/13/15/16/22 (8 radii); literal 9/11/12/13/15/20; spacing 1/2/3/11/14; keypad geometry is content — chrome must still tokenise |
| glass-calendar | sidebar 216, margins 6–30 | literal 10/11/12/14/15/26 (33 literals); radius 2/4.5/5/8/9/12/14/15/16; row heights 24/26/28/30; toggles ×5 glass version |
| glass-camera | sidebar 300, margins 20/32/38 | radius 10/12/14/15/30/38; heights 18/24/28/30/47/58; literal 96 (content) |
| glass-clock | margins 12–20, cards 248/292 | radius 8/12/14/16/22; literal 11×6/12/14/15 + display numerals; spacing 56; motion: none (tab switch teleports, 27-C15/C16) |
| glass-code | 220 sidebar, margins 14/84 | literal 12/13/15; radius 0; motion: none |
| glass-contacts | 200/280 cols, margins 14/84 | literal 11/12/15/22/24, no font tokens; avatar r32; motion: none |
| glass-dictionary | 220 sidebar | literal 12/14/15/22; motion: none |
| glass-disks | sidebar 248, margins 20 | spacing 7×3/24×5; radius 1.5/4/5/8/9/12/17; literal 9/24; springMs OutCubic ×1 |
| glass-files | sidebar 240 (token 232), margins 3–31 | literal 11×10/12; row height 26 (sidebar token 30 — Files rows denser, document or align); radius 5/8/9/12/14/16/18; **motion: none** (view switch, selection, sidebar all teleport; 27-F02/F10) |
| glass-fonts | 220 sidebar | literal 12/15; motion: none |
| glass-help | 220 sidebar | literal 14/15/18; motion: none |
| glass-mail | margins 14/20/84 | literal 11/12/14/15, no font tokens; rows 54/56; motion: none |
| glass-maps | 240/280 cols | literal 15×2; motion: none |
| glass-messages | 220/280 cols | literal 11/15; bubble radius 14 ✓; motion: none |
| glass-monitor | margins 18/20/24/37/102 | radius 2/3/4/5/18 (chart bars content, cards must be 14); spacing 3/5/14/18; springMs ×3 OutCubic |
| glass-music | sidebar 216, margins 8–58, top 78×5 | literal 11×10/12×8/14×3; radius 6/8/10/12/14/15/16/32; heights 14/18/22/28/30/34; top-margin 78 hero offset unexplained |
| glass-notes | margins 2–52 | literal 14×3; radius 8/10/12/14/16; spacing 2/3/6/10/14; sidebar selection teleports |
| glass-passwords | 280 cols, margins 10/14/20 | literal 12/15; rows 30; motion: none |
| glass-photos | sidebar 260, margins 4–104 | literal 11/12/30; radius 6/8/12/14/16; spacing 1/6/10/14/20/34; sliders ×2 + segmented ×4 glass versions |
| glass-podcasts | 260/280 cols | literal 11/15; motion: none |
| glass-presentation | 240 cols | literal 15/16/24/44; spacing 24; motion: none |
| glass-recorder | margins 14/20/84 | literal 12/15; radius 32 record button (content ✓); motion: none |
| glass-reminders | margins 2–86, grouped ×5 | literal 14×3; radius 4/4.5/6/8/10/11/12/13/14 (9 radii — worst in suite); rows 26/28/44/48; hardcoded accent/orange/red/grey |
| glass-screenshot | margins 20 ✓ | radius 10/14/46; segmented ×4 teleports; motion: none |
| glass-settings | §3 | best in suite; sidebar 242, no transitions, chevron 12 vs 14 |
| glass-spreadsheet | 260 col, margins 6/14/84 | literal 12/15; rows 24/26; motion: none |
| glass-stickies | 200 col, margins 14/20 | literal 12/14/15, no font tokens; radius 6/12; motion: none |
| glass-store | sidebar 220, margins 4–260, label col 62 | radius 3/9/10/11/12/14/17/18/95; literal 30; hardcoded artwork colours ×10 (content, keep); card expand teleports (27-A04 page spring) |
| glass-terminal | margins 3–28 | literal 7/11/12/13, no font tokens (mono content exempt, chrome not); radius 3/7.5/9/13/14/16/17/22 |
| glass-text | sidebar 240, margins 2–34 | radius 3.5/4/10/15/16/21/23; heights 20/28/30/32; motion: none |
| glass-translate | 296 col, margins 0/11/16/92 | literal 14/20×4; radius 10/12/15/16/20; heights 19/30/40; segmented ×3 teleports |
| glass-weather | margins 2–20 | literal 10/11×11/13/14/15 + display 24/28/30/84; radius 2.5/4.5/10/12/14/16/20; spacing 1/2/3 |
| glass-writer | 220/240 cols | literal 14/15; motion: none |

Cross-cutting patterns (fix once in glass-ui, inherit everywhere):

1. **The 84 px left margin** in 14 stub apps (books/browser/code/contacts/
   dictionary/fonts/help/mail/maps/messages/passwords/podcasts/recorder/
   spreadsheet/stickies/writer) is a hand-rolled sidebar offset — replace
   with real `GlassSidebar` 232 + 8 inset.
2. **Literal font sizes** in 30/38 apps; shell 100 %. Tokenise to §2 ramp.
3. **Radius drift:** every app invents radii; canonical set is
   6 chip · 9 row · 12 media · 14 card/sidebar · 15 button · 16 capsule ·
   18 panel · 20 window. Anything else needs a comment.
4. **Motion absence:** 18 apps have zero animation; the rest mostly fade
   colour at 180 ms. Pane/tab/selection changes must use Team8Motion
   (pane host or SelectionPill), controls Team8Controls.
5. **Hardcoded colours** outside artwork: reminders, terminal text
   `#eef1f8`×6, music `#17171d`, camera `#0b0b0f`, stickies — breaks
   light mode; use Theme tokens.
6. Sidebar widths in the wild: 200/210/216/220/232(token, unused)/240/242/
   248/260/262/280/288/296/300. Canonical 232; content columns (mail list,
   contacts detail) may differ but must be named tokens, not literals.

## 7. What "smooth" means here (acceptance, deep-27 §11)

For every transition/control: interrupt/reverse at 25/50/75 % with
position jump ≤ 0.5 px (ours: 0 by construction), opacity jump ≤ 0.01,
no frame > 2× interval, end state pixel-exact vs uninterrupted, focus/
selection/data correct at every interrupt point, 10× spam lands exact,
input live frame 1, RM path = fade only, light + dark. Demo harness
(`screenshots/apps8/team8/work/demo/`, scratch) runs the pane-host subset
deterministically via `stepForTest()` and prints jump measurements;
frame screenshots capture 25/50/75 % mid-transition in dark + light.
Frame-pacing on real hardware (60/120 Hz, Pratik's 185 Hz panel) is **not**
measured here — offscreen Qt only; that remains a hardware QA gate.

## 8. Coordinator wiring (exact)

1. **Register components:** move `docs/team8/Team8Motion.qml`
   → `apps/glass-ui/qml/`; add it to glass-ui
   `CMakeLists.txt` `QML_FILES`. Delete the `import GlassUI` line in it
   (same-module then; Theme resolves internally — verify with the module
   qmllint, self-import may also just work). (`Team8Controls.qml` was
   deleted frontend532 — its controls are the shipped canonical
   `GlassToggle`/`GlassSlider`/`GlassSegmented`/`GlassChevron`; never
   register or swap to a Team8 copy.)
   ⚠ Do **not** add `pragma ComponentBehavior: Bound` to it —
   bound inline components cannot be instantiated from other files
   (verified Qt 6.4: "Cannot instantiate bound inline component in
   different file"), which would break every consumer.
2. **Settings panes:** in `Main.qml`, replace the pane `Item` stack with
   `Team8Motion { id: paneHost; anchors.topMargin: 64; … currentIndex:
   indexOf(win.pane) }`, remove `visible:`/`anchors.fill` from each pane,
   route `goPane/goBack/goForward` through `paneHost.show/push/pop`
   (back = pop direction −1). Sidebar: add `Team8Motion.SelectionPill`
   behind the rows (targetY from selected row), drop per-row accent fill
   (keep white text when selected), sidebar width 242 → 232.
3. **Controls:** no swap — the canonical glass-ui
   `GlassToggle`/`GlassSlider`/`GlassSegmented`/`GlassChevron` are the
   shipped descendants of the Team8 controls (frontend532 deleted the
   stale `Team8Controls.qml`; registering/swapping to it would revert
   every Glass fix since polish8). Shell `ToggleTile/SliderLike` adopt
   the Glass geometry/physics.
4. **glass-ui fixes (§4):** GroupedSection header left-padding 14;
   SettingsRow divider → `Theme.separator`, label right constraint,
   detail height 48; SidebarItem radius 9 + accent-fill selection;
   button hover 80 ms + press scale .98; literal font sizes → tokens.
5. **Shell:** import GlassUI Theme (delete shell Theme duplicate), add
   `reduceMotion` wiring from Prefs, PanelTransition for the five panels,
   durations → §1 tokens.
6. **Apps:** sidebar 232 + 8 inset everywhere (kill the 84 px stub margin),
   page margin 20 (28 settings-form), radius set §6.3, font literals →
   tokens, pane/tab switches → Team8Motion host/SelectionPill.
7. **QA gate per app:** I2575 interrupt test + RM toggle mid-flight +
   dark/light screenshots before calling any app "smooth".

## 9. Qt 6.4 inline-component heap bug (read before editing Team8Controls)

Verified by bisection on this VM (Qt 6.4.2, offscreen; ASAN build masks
it): inside an **unbound** inline component, certain Repeater-delegate
bindings corrupt the heap (`free(): invalid next size`). Confirmed
triggers in the segmented delegate, each isolated: `selected: seg.value
=== modelData.value` (also parent-chain and context-property variants),
label `opacity`/`font.weight` bindings to `cell.selected`,
`Accessible.name: cell.modelData.label`, `Math.max` in delegate width,
and a readonly `implicitCellWidth: cellText.implicitWidth + 22` binding.
Team8Controls therefore syncs cells/ticks **imperatively**
(`_syncCells()`/`_syncDetents()` set plain properties, label
opacity/weight and `Accessible.name`; the label updates plain
`implicitCellWidth` via `onImplicitWidthChanged`). Do not "clean this up"
into bindings without re-running the demo harness on the target Qt. The
same caution applies to any future delegate inside Team8Motion/
Team8Controls inline components. Related: `pragma ComponentBehavior:
Bound` must NOT be added to either file — bound inline components cannot
be instantiated from other files on Qt 6.4 (verified), which would break
every consumer; unbound + imperative delegates is the working pattern.

## 10. Verification performed

- `qmllint` clean (rc 0, zero warnings) on both deliverable files:
  `qmllint -I <imports-with-GlassUI-qmldir+qmltypes> Team8Motion.qml
  Team8Controls.qml` (Qt 6.4.2). Note: pointing `-I` at the whole
  `iso/build/glass-ui` tree makes qmllint hang scanning build artifacts —
  use a minimal imports dir.
- Offscreen Qt harness (scratch, `screenshots/apps8/team8/work/demo/`)
  renders the demo scene and runs deterministic interrupt tests
  (`stepForTest`). Measured 2026-12-18: reverse at 25/50/75 % of a pane
  transition → **jump 0.000 px** at all three points, incoming pane
  enabled frame 1, settled exactly (x=0, opacity=1, outgoing hidden);
  10× rapid pane spam lands exact on pane 2 with others hidden;
  Reduce-Motion pane switch: x=0 throughout, opacity 0→0.99 in 120 ms.
  Mid-transition states: 50 ms → outgoing x −6.0/opacity .50, incoming
  x +6.0/opacity .50; 100 ms → −9.9/.17 vs +2.1/.83; 150 ms → −11.3/.06
  vs +0.7/.94. Panel mid-enter at 110 ms: scale .986, opacity .925,
  rise 2.8 px. PNGs in `iso/screenshots/apps8/team8/` (dark + light:
  main board, transition frames 25/50/75 %, panel mid-enter), visually
  checked. A VM reboot mid-task wiped apt Qt packages; they were
  restored by the package replay and all checks re-run after.
- Not verified: real-hardware frame pacing, 120/185 Hz, trackpad gesture
  velocity, screen-reader announcements, Devanagari label clipping.
  Those need Pratik's PC / KVM gate, same as the rest of Vision OS.
