# Vision OS QA Audit — premium mac bar

Date: 2026-12-18. Read-only audit. No code edited. Evidence crops: `screenshots/qa-01-*.png` … `qa-15-*.png`.

## Verdict

**Not premium. Not close.** Pratik's Dec 18 verdicts ("hella shit", "wtf is dock and wtf arre iconss") are correct on the evidence. The shell reads as a dark Linux theme with flat glyph tiles, not Liquid Glass macOS-first. Icons are the single biggest failure, followed by Dock construction, wallpaper, menu-bar glyphs, window chrome (square corners, no shadow), and grey-slab offscreen surfaces.

## Evidence scope — itself a P0

| Evidence | Date in tree | Trust |
|---|---|---|
| `qemu-round6-01-desktop.png` 1280×800 | Dec 18 05:13 UTC | Current desktop/Dock/menu bar only |
| `qemu-round5d-02-calendar.png` | Dec 18 earlier | Window chrome + Calendar, pre-icon/Dock redo (D/T tiles visible) |
| `icon-contact-sheet.png` 560×3100 | Dec 18 04:39 UTC | Rejected icon set |
| `glass-*.png`, `glass-shell-*.png` | Dec 17 16:57–22:45 UTC | **Stale offscreen** app/shell surfaces, grey/white fallback rendering |
| `shell-notifications.png`, `shell-widgets.png` | Dec 17 | Offscreen, demo data |
| Dialogs / sheets / alerts / popovers / context menus | — | **No screenshot exists** |
| Light mode, any surface | — | **No screenshot exists** |
| Live lockscreen in VM | — | **No screenshot exists** (only white offscreen `glass-shell-lock.png`) |
| Control Centre / launcher / search in VM | — | **No live screenshot exists** |

P0-QA1: Teams are shipping UI without current dark+light VM screenshots per surface. Stale Dec 17 offscreen grey slabs must never be presented as current UI proof.

## P0 — ship blockers

### P0-1 Icons: generic flat glyph tiles (rejected, replace entirely)
Evidence: `qa-15-icons-top.png`, `qa-01-dock-round6.png`.
- Every icon is the same formula: white pictogram centred on a flat coloured squircle with a thick pale outline. At Dock size the glyph occupies roughly the middle 50% of a 44px tile; metaphor detail is illegible.
- No layered material, depth, shadow, or per-app art direction. Settings is a sun/gear asterisk, Monitor a green stock-chart arrow, Store a shopping bag, About a blue "i". This is an Android icon-pack theme, not an OS icon system.
- Colour palette is saturated primary tiles side by side (blue/grey/black/white/green/blue/green/blue/grey in Dock) with no harmony; white Notes/Text tiles blow out against dark Dock.
- Contact sheet proves 16px versions collapse to coloured blobs with a white smudge.
Fix bar: original detailed artwork filling the canvas, one grid/optical padding, material depth, readable 16–256px, dark/light/tinted, enlarged Dock crop for Pratik verdict before integration claims. No tweak of this set.

### P0-2 Dock: thick double border, cramped, low, nearly touching screen bottom
Evidence: `qa-01-dock-round6.png`, measured on `qemu-round6-01-desktop.png` (1280×800):
- Plate approx x354–925 (571px wide), y724–~794 (~70px tall). Bottom margin only ~2–6px to the 800px screen edge — Dock looks glued to the bottom, not floating.
- Icon tiles 44×44px on 54px pitch, 10px gaps. First tile x372–416: left inset 18px from plate edge vs 10px inter-icon gaps — ends feel padded differently from middle.
- Icon row y740–784, centre y762. Plate centre ~y759. **Icons sit ~3px low**; top gap 16px (724→740) vs bottom gap ~10px (784→794). This is exactly Pratik's "down a lil not properly center".
- Border is a multi-pixel bevel stack: pure white (255,255,255) at x357/y731, grey bands at x354–368 — a ~14px left bevel zone. Reads as a plastic tray / double frame, not a 0.5px hairline glass plate. No visible translucency or refraction; interior is flat near-black (19,19,24).
- Separator before Downloads is a faint 1px line at ~x802 with asymmetric space: Monitor tile ends ~787, Downloads starts ~819 (32px zone) vs 10px normal gaps — right end still reads cramped/uneven.
- No running-indicator dots visible under any icon; no magnification/tooltip/badge evidence in any screenshot.
Fix bar: hairline plate, real translucent glass, larger icons, equal optical top/bottom gaps (pixel-measured, centre error 0px), symmetric end padding, ~8–12px float above bottom edge, separator spacing on the same grid.

### P0-3 Wallpaper: stripes + giant circles, watermark text
Evidence: `qa-03-desktop-wallpaper.png`.
- Default wallpaper is diagonal flat stripes with three huge translucent circles and a centred "Vision OS" watermark at ~40px. This is a test pattern with branding, not art-directed premium wallpaper. Circles clip awkwardly at all four edges; stripe banding is visible; centre text competes with windows.
- Menu bar and Dock sit on near-black bands, so glass translucency/refraction cannot be judged — and none is visible.
Fix bar: premium original wallpaper family, dark+light pairs, no watermark, luminance edges crossing Dock/menu zones so glass is provable. Stripes only as bend-test asset, never default.

### P0-4 Menu bar: 28px black strip, microscopic right glyphs, no glass
Evidence: `qa-02-menubar-round6.png`, pixel scan x600: rows y0–2 bevel (49→73→44 grey), y3–24 flat (20,20,24), y25–27 bottom border bands, wallpaper starts y28. Total 28px.
- Left menus are plain text with uneven optical spacing; "Vision OS" bold then File/Edit/View/Window/Help in muted grey — hierarchy is weak, tracking looks default, no app icon.
- Right side: three tiny glyphs (~8–10px, one looks like a grey square placeholder at ~x1110) then date/time. Glyphs are illegible at 1× and do not read as Search / Control Centre / Widgets. Earlier round5d had text "Search Controls Widgets" — either way it fails: text is not mac, microscopic glyphs are not usable.
- Flat opaque black, zero translucency over wallpaper. Not Liquid Glass.
Fix bar: proper 16–18px original glyphs, consistent 13px type, translucent material, measured spacing grid.

### P0-5 Window chrome: square corners, no shadow, thin titlebar, no fullscreen icon
Evidence: `qa-04-calendar-window.png` (round5d Calendar, window approx x160–1120, y48–~708).
- Corners are square 90°; window edge is a 1px grey rectangle with **no drop shadow** — window does not float over wallpaper, it is pasted on.
- Titlebar ~48px flat near-black, traffic lights ~12px at left with title text immediately after; no toolbar capsules, no sidebar, no glass. Green button behaviour (centres instead of maximising, per Pratik) and missing fullscreen icon are already ordered fixes — no screenshot proves either yet.
- Calendar body: month grid cells are uniform mid-grey slabs (#4a4a4a-ish) with huge empty cell interiors, weekday header misaligned over columns (Mon label sits left of first column), right inspector fields are grey pills, ~180px dead black space below the grid. Typography: "December 2026" bold is fine, everything else is default grey-on-black with weak hierarchy. Developer disclaimer text at bottom-left in 11px grey is shipped-UI slop.
Fix bar: rounded corners + real shadow, unified toolbar, traffic-light cluster + fullscreen icon, content density/hierarchy pass per app, no dev disclaimers in UI.

### P0-6 Lockscreen: no live evidence; offscreen shot is a white void
Evidence: `qa-05-lock-offscreen.png` (1280×800): pure white background, one dark pill "Unlock live session" at y~660–700. No date, no clock, no user picture, no wallpaper, no glass. If this resembles the live lock at all, it is broken; if it does not, QA has no proof of the real one. Either way P0.
Fix bar: VM screenshot of real lock (dark+light wallpaper), glyph-glass date/time top-centre no box, picture-only single user, password reveal, wrong-password shake.

### P0-7 Control Centre / launcher / search: grey slabs (stale offscreen)
Evidence: `qa-06`, `qa-07`, `qa-08`.
- Control Centre (340×420): flat mid-grey panel, two huge grey pills Wi-Fi/Bluetooth "Off" with no glyphs, no blue ON state shown, volume slider with em-dash value, "Lock Off" pill (nonsense state), ~40% empty grey below. No glass, no hairline, no capsules.
- Launcher (880×560): flat grey, two letter tiles L/V (LibreOffice/Vim) top-left, 90% empty. Letter tiles are exactly what Pratik rejected in the Dock.
- Search (640×420): grey panel, one search field, two text rows, 80% empty. No icons, no categories, no results grammar visible.
These may be stale, but they are the only evidence in tree. P0 until live VM screenshots replace them.

### P0-8 Dialogs/sheets/popovers/context menus: zero evidence
No screenshot of any dialog, sheet, alert, popover, context menu, open/save panel, or permission prompt exists in `screenshots/`. Pratik ordered dialogs-everything Dec 18 10:06 IST. Cannot audit what was never captured; assume unbuilt/unproven.

### P0-9 Notifications/widgets: demo data on grey slabs
Evidence: `qa-12-notifications.png` (404×788), `qa-13-widgets.png` (384×748).
- Both are flat mid-grey rounded rectangles, no translucency over wallpaper, no hairline rim, no glass.
- Notifications ship "(demo)" labels, letter avatars S/G/G, duplicate Snooze/Snooze 15m buttons on one card, "Send test notification" button in UI. Demo content in a shipped surface = slop.
- Widgets: clock/calendar are passable layout, but Weather is an unavailable placeholder and Battery shows "No battery" as a giant headline — honest, but a premium OS hides absent hardware instead of headlining it. ~15% dead grey at bottom.

## P1 — major polish failures

### P1-1 Files: empty black void, no icons anywhere
`qa-09-files.png` (980×620): sidebar text-only (no folder icons), duplicate "Home" pill + "home" title, search field oversized, empty state is a thin circle outline + text centred in ~700×500px of black, path bar leaks build path `/home/hatch/workspace/glass-os/iso/build/home`, "Tags arrive with the metadata store (ISO)" dev note in sidebar. Finder-like in name only.

### P1-2 Settings: closest to mac, still flat
`qa-10-settings.png` (860×600): grouped inset list and blue toggle are right direction, but sidebar has **no icons** (text rows only), profile avatar is a blue circle with letter P, accent dots have no selected ring visible, Liquid Glass slider has no Clear/Tinted end labels/icons, ~45% dead space below, dev note about live theme propagation at bottom. Sidebar selection is a dark blue slab with white text — heavier than mac.

### P1-3 Store: skeleton text page, not a store
`qa-11-store.png` (860×580): title duplicated ("Store" titlebar + "Store" H1), flatpak-missing error as first line, compatibility lanes as a text list, "This skeleton performs no installs yet" in UI, one grey button, 55% empty black. No Discover/categories/search/detail/updates — already ordered, zero visual proof yet.

### P1-4 Calculator: grey pill grid floating in black
`qa-14-calculator.png` (640×560): display "0" right-aligned with "Tape" label stranded mid-window, buttons are uniform grey pills with ASCII operators (/ * - + sqrt( pi ^), no colour hierarchy for operators/equals, memory row cramped, right half and bottom third empty. Window is far larger than content.

### P1-5 Typography system-wide
13px density is claimed but screenshots show mixed sizes: menu bar ~13px, Calendar disclaimer ~11px, Settings rows ~15px, Store body ~14px, widget clock ~40px. No consistent type scale, muted grey (#8a8a8a-ish) secondary text on near-black is low contrast, bold is used as the only hierarchy tool. Tabular numbers not evident in clock/date.

### P1-6 Colour/material system-wide
Everything is near-black (#141418-ish) + mid-grey pills + one blue. No translucency, no specular rim, no refraction visible on any surface in any screenshot — Liquid Glass is currently a name, not a material. Grey slabs in offscreen shots (#808084-ish panels) suggest fallback rendering is unfinished, not a designed frosted tier.

### P1-7 Alignment/spacing specifics
- Dock centre error ~3px low, end insets 18px vs 10px gaps (P0-2).
- Calendar weekday header offset from grid columns; inspector field widths uneven (time field ~110px vs notes ~220px on same row).
- Files sidebar section headers (Favourites/Locations/Tags) at x~12 while rows at x~20 — header/row indent mismatch; toolbar back button and Home pill heights differ.
- Settings sidebar rows ~36px tall with text baseline varying vs profile block; content column starts x~232 leaving sidebar 220px mostly empty below General.
- Notifications card action pills wrap inconsistently (2 vs 3 buttons), timestamps right-aligned but red dot + time on first card only.
- Menu bar right glyph cluster spacing is tighter than left menu spacing; date/time baseline sits ~1px high vs glyphs.

### P1-8 Light mode, accessibility states, hover/pressed/disabled
No evidence at all. No light screenshots, no Reduce Transparency/Contrast/Motion captures, no hover magnification, no pressed states, no focus rings. Premium claim is untestable until captured.

## What is actually okay (keep)
- Calendar/Settings grouped-list direction, blue ON toggle colour, traffic-light order, Dock separator concept, search grammar and PAM lock (functional, from builder handoffs — not visual proof).
- Honesty labels (no fake weather/battery/installs) — keep the honesty, remove the dev-note presentation.

## Required proof before any "premium/done" claim
1. Icon V2 contact sheet + enlarged Dock crop, Pratik verdict.
2. VM screenshots dark+light: desktop, lock, menu bar, Dock rest+hover, launcher, search, Control Centre, notifications, widgets, one dialog/sheet/context menu, Files, Settings, Store, Calendar.
3. Pixel measurements: Dock centre error 0px, equal gaps, hairline borders, menu glyph size, window corner radius + shadow.
4. No demo/dev/disclaimer text in any shipped surface screenshot.
5. Wallpaper default replaced; stripes only in bend-test captures.
