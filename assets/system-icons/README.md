# Glass OS system icons

One vocabulary for every small glyph: menu bar, Control Centre,
Settings sidebar, toolbars, dialogs, notifications, status.

- **58 glyphs**, 24-unit grid, 2.0 stroke (1.33px at 16px optical,
  ~1.5px at 18px), round caps/joins, optical box 3..21.
- `svg/<name>.svg` — original geometry, `stroke="currentColor"`,
  tint freely for dark/light/blue-ON. Regenerate:
  `python3 generate_system_icons.py`.
- `manifest.json` — each name mapped to its **MacTahoe** (locked
  repo, GPL-3.0) freedesktop symbolic equivalent (54/58; gaps:
  control-centre, appearance, sort, more — no MacTahoe equivalent,
  original only). Theme-level status/action icons should resolve
  through MacTahoe symbolic; shell chrome draws the same shapes via
  `shell/qml/SystemIcon.qml` (Canvas, tintable, no theme dependency,
  never a unicode character).
- Contact sheet: `screenshots/system-icons.png` (dark+light,
  52px enlarged + 16px optical, menu-bar strip mock).
  Regenerate: `python3 render_contact_sheet.py` (ImageMagick).

## Wired in shell (Dec 18, 2026)

- MenuBar: search / control-centre / widgets drawn glyphs (was
  ⌕ ⛭ ▦); new status icons wifi/wifi-off, bluetooth, sound/mute,
  battery + % (click status → Control Centre), 28x22 hit areas.
- ControlCentre tiles: wifi, bluetooth, sound-mute, focus, sun,
  lock drawn in blue-ON/grey-OFF circles (was ≋ ᛒ ♪ ☾ ☀ ⚿).
  `ToggleTile.icon` replaces deprecated `glyph`.
- NotificationCard fallback: bell glyph (was app initial letter).
- LockScreen More: drawn `more` dots (was •••).
- `SystemIcon.qml` registered in shell CMake QML_FILES.

## Audit remainder (apps, not this team's files)

15 app QML files still use unicode glyphs (glass-ui EmptyState ○,
GlassAlert !, GlassContextMenu ✓; Files sidebar ◷⌂▭≡↓▲♪▶▣♻;
Settings PaneIcon ◑◎≋ᛒ♪▭●⛨⚙; Notes/Reminders/Calendar/etc.).
Adoption path for main/apps teams: copy `SystemIcon.qml` pattern
into glass-ui as `GlassIcon` (same names/geometry) or load
`svg/*.svg` with currentColor replaced; Settings PaneIcon chips
keep colours, swap glyph text for appearance/accessibility/wifi/
bluetooth/sound/display/users/privacy/gear. Traffic lights +
fullscreen disc already drawn in glass-ui TrafficLights — keep.
Letter-tile fallbacks remain only where a real app icon fails to
resolve (Dock/Launcher/Search) — MacTahoe integration removes those.
