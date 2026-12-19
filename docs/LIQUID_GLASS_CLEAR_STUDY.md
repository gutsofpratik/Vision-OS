# Liquid Glass Clear — material study (Dec 19, 2026)

Source: Pratik's macOS screenshot (Clear setting, not Tinted).
Studied behaviour only; no wallpaper/assets copied.

- **Colour is the wallpaper.** CC pills read blue because the art
  behind them is blue; the Dock reads green over green art. The
  material itself is neutral: near-transparent white veil
  (~0.06-0.17 alpha) + blur + saturation lift (~1.35) in the
  compositor. A charcoal/blue-grey fill is Tinted, not Clear.
- **Menu bar is fully transparent.** No fill, no strip, no
  hairline; white text/icons directly on wallpaper. Only the
  open Control Centre glyph gets a soft pill highlight.
- **Control Centre has no panel.** Pills/cards float directly on
  wallpaper with ~10px gaps; toggle pills are full capsules
  (radius = height/2), cards radius ~26, icon circles a lighter
  white step, sliders white track. Each pill carries its own
  specular hairline (white ~35-40% top) and soft diffuse shadow.
- **Dock is a clear plate**, radius ~28, hairline white ~35%,
  icons saturated against the bled-through colour, separator a
  faint white line.
- **Shadows are soft and low**: wide falloff, low opacity, no
  hard dark band under translucent bodies.
- Legibility comes from blur+saturation+white text, not from
  darkening the fill. Reduce Transparency / Increase Contrast
  still restore solid surfaces.

Implemented: shell + glass-ui Theme Clear fills, transparent
menu bar, panel-less CC, Dock radius 28, softer shadow stack,
KWin effect presets (tint 0.05-0.07 Dock/CC, saturation to
1.38). Per-pill refraction: shell publishes CC pill/card rects
(~/.config/GlassOS/glass-rects-controlcentre.json via
ShellPrefs.publishGlassRects); effect mtime-caches them and the
composite shader takes the nearest pill SDF (max 24), so
displacement/specular/mask bend at each pill edge. Menu text
carries a soft halo instead of a bar fill. VM screenshot is
still the verdict (uniform-array + rect timing unproven live).
