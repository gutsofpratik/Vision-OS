# VisionGlass native decoration (org.glassos.visionglass)

Foreign-window compat chrome as a KDecoration3 plugin, replacing
the Aurorae SVG theme as the selected decoration (the theme stays
shipped as fallback). Aurorae v2 could not clip rounded bottom
corners, show traffic-light glyphs cluster-wide, or follow the
shell's Dark/Light + Clear/Tinted appearance — Pratik's Dec 23 2026
VMware photo showed the result: a separate dark strip with discs
above the Firefox tab bar, a square top-left corner sticking out,
and a thin frame line around the app.

## Two styles

- **titled** (server-side apps: Qt, XWayland, Wine, Waydroid):
  30px glass titlebar, exactly three 12px discs on the left
  (close/minimise/maximise, 20px hit cells, first disc edge 14px),
  cluster-hover glyphs, centred caption, 14px corners clipped by
  KWin on all four sides, 1px outline, shared soft shadow, 7px
  resize-only edges/corners with resize cursors. Maximised keeps
  the titlebar and bottom radius; fullscreen gets no decoration.
- **shadow** (no longer selected by any shipped rule): shadow,
  outline, rounded clipping and resize edges only, buttons left
  to the app. Retired Dec 26 2026 (Pratik: Firefox update removed
  every button): app-drawn buttons are app-level compat and break
  on app updates, so kwinrulesrc now forces **titled** server
  decoration for every foreign window generically. The style
  stays in the plugin for a user who explicitly sets a
  shadow-policy KWin rule for one app.

Appearance (dark/light, Clear/Tinted glassAlpha, Reduce
Transparency, Increase Contrast) is read from the shared glass-ui
store and refreshed on KWin reconfigure, which the shell already
requests after mirroring appearance into kwinrc.

## Fallback

If the plugin fails to load, KWin falls back to Breeze with the
same XIA buttons — never to no chrome. The Aurorae VisionGlass
theme remains installed for manual selection.
