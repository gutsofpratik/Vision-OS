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
