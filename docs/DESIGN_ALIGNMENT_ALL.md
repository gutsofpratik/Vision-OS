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
- **`Disclosure`** — accordion (27-C21): height springs at control response,
  content fades + rises 8 px, chevron rotation is caller's binding
  `rotation: progress * 90`. RM: final height frame 1, fade only.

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
