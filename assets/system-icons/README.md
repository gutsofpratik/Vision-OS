# Vision OS system icons

ONE icon family: **MacTahoe everywhere** (Pratik, Dec 19, 2026 —
"if we are using MacTahoe then only MacTahoe icons, no other icon,
it will not suit").

- App/Dock icons: MacTahoe full-colour (GPL-3.0), aliases in
  `assets/icon-theme-src/aliases.tsv`.
- System glyphs — sidebar, menu bar, Control Centre, Settings,
  toolbars, dialogs, notifications, status: **MacTahoe symbolic**
  subset vendored in `mactahoe/` (169 Vision names, one SVG each,
  placeholder-white fill tinted at runtime by GlassIcon/IconTint).
  `manifest.json` maps every Vision name to its MacTahoe symbolic
  glyph. Unknown name = loud magenta `?`, never a quiet ring.
- Foreign apps: MacTahoe theme symbolic dirs (status/actions/
  devices/places) install with the theme; no second theme.
- Phosphor set removed Dec 19, 2026. Do not reintroduce a second
  icon family.
- Honest style note: MacTahoe symbolic glyphs are 16px GNOME-register
  outlines, thinner than Tahoe's solid system symbols. Coverage is
  complete (169/169 mapped, zero missing); the register difference
  is a known gap, not hidden.
