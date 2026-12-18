# Shell Polish Audit — Team 7 (Dec 18, 2026)

Scope: Dock / menu bar / Control Centre / Search / Launcher /
Notifications / Widgets / Lock — completeness, polish, smoothness,
alignment. **No existing shell file was edited.** A separate
shell-polish agent owns `shell/qml` edits; Team 7 deliverables are
new drop-in components (`shell/qml/Team7*.qml`) plus this audit.
The coordinator integrates; nothing below is live until wired.

Specs checked: menu tracking · Dock warped-ruler + running dots +
floating pixel-centred plate · panel enter/exit interruptible ·
Control Centre blue ON, hairline, no coloured curves · lock
glyph-glass, no box, picture-only single user · notifications
glass, no demo labels.

## Verdict per surface

| Surface | State today | Team 7 component |
|---|---|---|
| Dock | Warped ruler + dots + floating plate exist; magnification peak offset 4px; tooltip can stick; letter flashes while icon loads | `Team7DockPlate` |
| Menu bar | Real tracking menus; exit animation clipped by instant window-height collapse; disabled-item hover paints white-on-light; right-side text top-aligned vs centred icons; Restart/Shut Down fire with no confirmation | `Team7TrackingMenu` |
| Control Centre | Blue ON + hairline, no coloured curves ✓; slider shows ~8% fill at 0%; Lock tile wears a switch it doesn't have; no keyboard/Accessible | `Team7ControlTile`, `Team7GlassSlider` |
| Panels (all) | Enter/exit interruptible via Behaviors ✓ but three copy-pasted Behaviors per panel can drift; no reduce-motion path in shell Theme | `Team7GlassPanel` |
| Search | Prefix grammar + Hinglish + calculator; broken icon path = blank tile; row text can push kind tag out | `Team7SearchRow` |
| Launcher | Real XDG grid, filter, arrows; square icon corners paint over rounded tile; broken icon = blank tile; Left/Right arrows don't move | `Team7LauncherCell` |
| Notifications | Glass cards, grouped centre, Focus, banners spring in; **no demo labels in UI** ✓ (demo seed is env-gated `GLASS_DEMO_NOTIFICATIONS`, labelled, QA-only — keep it that way); banner removal jumps; urgency dot shows when urgency undefined; permanent Snooze/Dismiss pills | `Team7NotificationCard` |
| Widgets | Clock/calendar/weather/battery, edit hide/resize/reorder, honest weather/battery; calendar grid left-heavy (292px in 328px); reorder is pills, not drag | `Team7WidgetCard` |
| Lock | Picture-only single user ✓, no box ✓, PAM honest ✓; glyph outline promised in comment but only a glow copy is drawn; hidden password field still clickable/focusable at opacity 0; proportional digits shift the centred clock | `Team7LockClock`, `Team7LockUser` |

## Findings (concrete)

### Dock (`Dock.qml`)
1. **Magnification peak 4px off cursor.** `pointerX` adds `plate.x`
   (window coords) while `cellCentre()` is plate-relative.
   `Team7DockPlate` keeps pointer + centres in plate coords.
2. **Tooltip sticks.** Label set on per-icon `MouseArea.onEntered`,
   never cleared in gaps; plate-hover exit is the only clear.
   Team7 tracks the whole plate, nearest centre wins.
3. **Centring arithmetic vs comment.** Comment claims 44px icon /
   10px gaps; code is 46px icon in a 48px cell in a 64px plate →
   icon top/bottom gaps 9px, dot bottom gap 3px, icon+dot group
   centre 35 vs plate centre 32. Team7: icon y=6, dot y=54, group
   6..58, centre exactly 32; side padding 10, pitch 60.
4. Letter fallback visible while icon is *loading* (status ≠ Ready),
   flashing behind real icons. Team7: letter only on Error/no icon.
5. No press feedback, no right-click menu, no drag-reorder,
   no auto-hide/magnification settings, Downloads and Trash both
   open `glass-files` (Trash should open the Trash location).
   Team7 adds press dip + `contextRequested` signal; menus/reorder
   remain coordinator/backend work.

### Menu bar (`MenuBar.qml`)
1. **Exit animation clipped.** Window height is bound to
   `openMenu !== ""`, so closing collapses height to 28px instantly
   while the panel fades — the fade happens off-window. Keep the
   window expanded while the panel is `shown`
   (`Team7TrackingMenu.shown` / `panelHeight`).
2. **Disabled hover white-on-light.** Hover sets `highlight` even
   for disabled items; label colour keys off highlight alone.
   Team7 only highlights enabled items.
3. **Right-side alignment.** Battery %, clock and Focus `Text`s are
   top-aligned in the 28px row while icons are vertically centred.
   Centre every child (or use a Row with `anchors.verticalCenter`
   per item). Not fixed by Team7 components — coordinator edit.
4. **Restart… / Shut Down… run `systemctl` immediately** — the
   ellipsis promises a dialog. Add a confirmation sheet (GlassAlert)
   before wiring those actions anywhere.
5. No shortcut-glyph column, no submenus; long labels collide with
   the detail column (Team7 elides). Escape/arrows only work when
   the surface holds keyboard focus (documented in-file).

### Control Centre (`ControlCentre.qml`, `ToggleTile`, `SliderLike`)
- Blue ON (`#0a84ff` circle + switch), grey OFF, hairline borders,
  specular top edge only — **no coloured curves ✓**.
- `SliderLike` forces `Math.max(26, …)` fill: 0% looks ~8% full,
  and there is no thumb. `Team7GlassSlider` is exact + thumb +
  arrow keys.
- Lock is an action wearing a toggle switch. `Team7ControlTile`
  `actionMode` shows a chevron.
- Missing vs macOS CC: AirDrop, Stage Manager, Dark Mode tile
  (Light Appearance covers it), keyboard brightness, Now Playing,
  accessibility shortcuts, edit-controls, long-press to expand
  Wi-Fi/Bluetooth lists. All need backends first — do not fake.
- Fixed 340×636 window: status text wrapping to 2 lines is close
  to overflowing the column. Size to content or scroll.

### Panels / motion (`Theme.qml`, all overlays)
- Enter/exit are interruptible today (Behavior retargeting) ✓.
  `Team7GlassPanel` collapses opacity/scale/slide onto one
  `progress` so they cannot desync on a fast toggle, and adds a
  `reduceMotion` switch.
- Shell `Theme` has no reduce-motion / reduce-transparency tokens
  (glass-ui Theme does). Wire ShellPrefs → Theme and pass
  `reduceMotion` into Team7 components.
- Banner toasts spring in but vanish instantly on expiry/removal;
  remaining banners jump up. Animate slot height to 0 on removal.
- No `Accessible` roles anywhere in shell QML today. Team7
  components carry role/name/checked; coordinator should extend
  to titles, tiles and rows as they integrate.

### Search / Launcher
- Search: settings rows honestly say pane deep-link is pending;
  no recents, no preview pane, no clipboard results. Launcher:
  no folders/categories, no page dots, no drag-to-Dock, arrow
  navigation is Up/Down only (step 8 hardcoded to 104px cells in
  an 880px panel — correct today, brittle if panel width changes).
- Both: broken icon path → blank tile (letter only when path is
  empty). Team7 cells/rows fall back on `Image.Error` and clip
  icons to their rounded tiles.

### Notifications
- Glass + hairline, blue primary ✓. **No demo labels in the UI**;
  the `(demo)` seed in `notificationserver.cpp` is env-gated and
  labelled — screenshot QA must keep using it only as QA, never
  present demo items as real.
- Centre height math (`parent.height - 140`) breaks when the
  D-Bus-unavailable warning line appears. Anchor the list between
  header and footer instead of subtracting a constant.
- No per-app collapse/stack expand; time string is backend-static
