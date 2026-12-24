# Vision OS Settings — Alignment + Motion (Team 8)

**Date:** 2026-12-18 IST. Settings-specific extract of
`DESIGN_ALIGNMENT_ALL.md` (all-apps audit + motion tokens + coordinator
wiring live there; this file is the Settings pixel grid + measured audit).
Components: `iso/docs/team8/Team8Motion.qml` (pane host `show/push/pop`,
12 px/200 ms direction-aware, subpage 28 px, interruptible 0 px jump,
Reduce-Motion 100 ms fade) + `Team8Controls.qml` (Team8Toggle/Slider/
Segmented drop-ins, same API as GlassToggle/GlassSlider/GlassSegmented).
glass-ui CMake has no auto-include, so registration is coordinator wiring
(DESIGN_ALIGNMENT_ALL.md §8) — no existing file was edited by Team 8.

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


## Wiring (Settings)

1. Register Team8Motion in glass-ui (DESIGN_ALIGNMENT_ALL §8.1;
   Team8Controls deleted frontend532 — Glass controls are canonical).
2. `Main.qml`: pane stack → `Team8Motion` host (`currentIndex` from
   `win.pane`, `goBack` = pop −1, forward = push +1); remove per-pane
   `visible`/`anchors.fill`; search results stay instant swap (27-A01).
3. Sidebar: width 242 → 232; `Team8Motion.SelectionPill` behind rows;
   drop per-row accent fill, keep white selected text.
4. No control swap — shipped GlassToggle/GlassSlider/GlassSegmented
   are the canonical descendants (frontend532); never swap to Team8.
5. Fix list §3 items 3–15 in panes/glass-ui; QA: interrupt reverse at
   25/50/75 %, RM mid-flight, dark+light screenshots.
