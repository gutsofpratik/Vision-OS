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
  (doesn't age while the centre is open).

### Widgets
- Honest weather ("Add a place…") and battery ("Mains power" /
  no-battery text) ✓ — keep, never invent readings.
- Calendar 292px grid in 328px inner width sits left-heavy;
  `Team7WidgetCard.centreContent` centres card content.
- Edit mode is Hide/Up/Down pills — no drag, no jiggle, no
  S/M/L gallery, no stacking, no desktop widgets. Layout
  persistence via ShellPrefs is real ✓.

### Lock (`LockScreen.qml`)
- Picture-only single user ✓ (avatar at rest, click reveals
  name+password), no box ✓, PAM real with labelled prototype
  fallback ✓, Escape never unlocks ✓, notifications show
  app+summary only (body hidden) ✓.
- Glyph-glass: comment promises a glyph-registered outline; code
  draws only an offset glow. `Team7LockClock` uses `Text.Outline`
  (translucent fill + white-translucent outline) over a faint glow.
- Hidden password capsule is opacity 0 but still clickable and
  focusable before reveal. `Team7LockUser` disables it until
  revealed, and owns shake/error/Show-Hide behind signals.
- Proportional digits make the centred clock shift each minute.
  Team7 uses a fixed-width centre-aligned slot; true tabular
  figures need `font.features`, which this Qt's Font type rejects
  (qmllint) — revisit on Qt upgrade.
- No Caps Lock warning, no password hint, no attempt throttling
  UI; Sleep/Restart/Shut Down in the More menu have no
  confirmation (same issue as menu bar).

## Components delivered (`shell/qml/Team7*.qml`)

All import only `QtQuick` + `GlassShell` (Theme/SystemIcon/
GlassPanel/PillButton) and reference **no C++ singletons**
(Apps/System/Notifications/ShellPrefs) — parents pass data in and
handle signals, so each is independently wireable.

| File | Replaces / fixes |
|---|---|
| `Team7GlassPanel.qml` | Copy-pasted panel Behaviors; one interruptible progress; `shown` for window visibility |
| `Team7DockPlate.qml` | Dock plate: warped ruler same-coords, pixel-centred icon+dot, gap tracking, press dip, right-click signal |
| `Team7TrackingMenu.qml` | Menu titles+dropdown: tracking, keyboard, disabled-hover fix, elide, exit stays visible |
| `Team7ControlTile.qml` | CC tile: blue ON, hairline, actionMode chevron, elide, keyboard, Accessible |
| `Team7GlassSlider.qml` | Exact fill at 0%, thumb, arrow keys, Accessible |
| `Team7NotificationCard.qml` | Hover-reveal Snooze/Dismiss, urgency-dot guard, icon fallback, line caps |
| `Team7LockClock.qml` | Real glyph outline + glow, fixed-width slot, no box |
| `Team7LockUser.qml` | Picture-only user, disabled-until-revealed field, shake/error signals |
| `Team7LauncherCell.qml` | Clipped icon, Error fallback, press dip, running dot |
| `Team7SearchRow.qml` | Clipped icon tile, Error fallback, elide, Accessible |
| `Team7WidgetCard.qml` | Centred content, edit pills as signals, hairline glass |

## Wiring for the coordinator

1. Add the 11 files to `shell/CMakeLists.txt` `QML_FILES`
   (Team 7 did not edit CMake — ownership).
2. Swap usages one surface at a time; each component's header
   comment carries its contract. Order by risk: ControlTile/
   GlassSlider → SearchRow/LauncherCell → NotificationCard →
   WidgetCard → GlassPanel (all overlays) → TrackingMenu
   (+ window-height-while-`shown`) → DockPlate → LockClock/LockUser.
3. Menu bar: keep window height `28 + menu.panelHeight + 10`
   while `menu.shown`; centre right-side texts; confirm before
   Restart/Shut Down (also on lock More menu).
4. Pass `reduceMotion` from a new shell Theme token fed by
   ShellPrefs/Settings; same for reduce-transparency.
5. Banner removal: animate slot height to 0 before model removal
   completes (or ListView with remove/displaced transitions).

## Verification

- `qmllint` (CMake invocation: `--bare -I build/glass-shell
  -I /usr/lib/x86_64-linux-gnu/qt6/qml --resource …GlassShell.qrc`)
  on `shell/qml/Team7*.qml`: **0 warnings**.
- Screenshots (dark + light, all components composed):
  `screenshots/apps8/team7/team7-shell-dark.png`,
  `team7-shell-light.png`. Rendered offscreen from the real
  components + real Theme/SystemIcon/PillButton via a scratch
  harness in `screenshots/apps8/team7/work/` (deleted after use);
  sample labels are harness data, not shell state. Lock panel is
  dark in both shots by design.
- No ISO built. No existing shell file modified.

## Finisher verification (Dec 18, 2026, second agent)

Re-verified independently: `qmllint 6.4.2 --bare
-I build/glass-shell -I /usr/lib/x86_64-linux-gnu/qt6/qml
shell/qml/Team7*.qml` → **0 warnings, rc=0** (11 files), both
before and after the fixes below. Both screenshots inspected
visually: blue ON switches, grey OFF, exact slider fill + thumb,
Lock chevron, disabled menu item readable in light theme (no
white-on-light), checkmarks + separator, search kind tags,
launcher running dots, notification card with no demo label,
centred widget card + edit pills, lock glyph-outline clock with
no box over dark panel in both themes, Dock warped ruler with
peak + tooltip centred on the hovered icon, separator before
stacks. Minor harness artefacts (not component defects): empty
lower half of the Control Centre panel, letter tiles (harness
passed no icon paths).

Defects found by inspection and fixed **in Team7 files only**:

1. `Team7TrackingMenu`: on close, `itemsFor(openTitle)` emptied
   the model and panel x reset to 10, so the exit fade would show
   a shrinking blank panel jumping left — defeating the stated
   exit-animation fix. Added `lastTitle` retention for model + x.
   `moveHighlight` also landed on a disabled item when every item
   was disabled/separator; now clears to -1.
2. `Team7WidgetCard`: `implicitHeight` omitted the title (content
   column + 34px edit fudge), leaving edit pills tight against
   the bottom edge in both screenshots. Now whole-column height
   + margins.
3. `Team7DockPlate`: icon image not clipped to its rounded tile
   (the LauncherCell fix was missing here); tooltip
   `visible: hoverIndex>=0` killed its fade-out and its text
   emptied mid-fade — now opacity-driven with retained name;
   press dip was suppressed when magnification was off.
4. `Team7LauncherCell` / `Team7SearchRow` /
   `Team7NotificationCard`: letter/bell fallback showed while the
   icon was still *loading* (status ≠ Ready), the same flash
   Team7DockPlate fixes. Now Error/no-icon only.

Still open (coordinator, unchanged from audit above): CMake
`QML_FILES` registration, per-surface wiring, menu-bar window
height while `shown`, right-side text centring, Restart/Shut Down
confirmation, reduce-motion/transparency Theme tokens, banner
removal height animation, Trash target, Dock context menu/
reorder/auto-hide, Launcher Left/Right arrows, notification
centre height math + ageing time strings, lock Caps Lock/hint/
throttling. Screenshots predate the four fixes above (visual
delta: widget-card bottom padding only); re-shoot at integration.

## Integration (Dec 18, 2026, shell-integration chunk)

Decision: the **live wired set** (Main/Dock/MenuBar/ControlCentre/
LockScreen/… in `shell/CMakeLists.txt`) is the one shell set. The 11
`shell/qml/Team7*.qml` orphans (not in CMake, no code references) were
**deleted** after porting every still-present audit finding into the
live files:

- Dock: magnification peak 4px offset fixed (pointer now plate
  coords, same space as `cellCentre`); tooltip clears on icon-gap
  exit, not only plate exit; letter fallback only on `Image.Error`/
  no icon (no loading flash), same for Downloads/Trash.
- Menu bar: window stays expanded while the exit fade runs and the
  last menu/submenu model is retained, so closing no longer collapses
  height to 28px / blanks the panel mid-fade; disabled rows never take
  the highlight (detail/checkmark white-on-light fixed); keyboard
  highlight clears when every item is disabled. Right-side text
  vertical centring and Restart/Shut Down 2-tap confirm were already
  fixed in the live set — verified, untouched.
- Search/Launcher/NotificationCard: broken icon path now falls back
  on `Image.Error` (letter/glyph), not only on empty path, and not
  while loading.
- Already fixed before this chunk (verified, not regressed): exact
  slider fill at 0% + knob, CC content-following height, lock
  Accessible/reduce-motion, shell Theme reduce-motion tokens (tokens
  exist; `Theme.reduceMotion` is still not fed from ShellPrefs —
  LockScreen reads `a11y/reduce-motion` itself).
- Still open from the audit (not in this chunk's candidate list):
  Dock icon+dot group centring arithmetic, Trash opens `glass-files`
  (not the Trash location), Launcher Left/Right arrows + square icon
  corners, banner removal jump, widgets calendar centring/drag
  reorder, lock Caps Lock/hint/throttling, notification-centre height
  math + ageing times.

MPRIS Now Playing landed in the same chunk: `shell/src/mpris.h/.cpp`
(QML singleton `Mpris`) watches `org.mpris.MediaPlayer2.*` on the
session bus (ListNames + NameOwnerChanged + PropertiesChanged),
exposes title/artist/album/artUrl/playbackStatus/playerName/
canPlayPause/canNext/canPrev + `playPause()/next()/previous()`;
selection prefers Playing > Paused > Stopped. Control Centre card is
wired to it (artwork, pause glyph while Playing, per-control
enablement); no player = honest "Nothing playing". Note: nested
Metadata `a{sv}` arrives as `QDBusArgument` and must be demarshalled
explicitly — `toMap()` is empty (caught with a fake QA player).
Screenshots: `screenshots/integrate/cc-{dark,light}-enlarged.png`
(no player) and `cc-mpris-qa-*-enlarged.png` (labelled fake QA
player harness data, not a real track). No ISO built.
