# Liquid Glass sources

Direction rule: every change must move Vision OS closer to macOS
Liquid Glass, never away. No Apple assets, fonts, wallpapers or
trademark glyphs from any source.

## Used

- **OverShifted/LiquidGlass** — MIT, © Sepehr Kalanaki.
  Exponential magnification profile and angular glow adapted into
  `effects/kwin-glass/shaders/glass_composite.frag` (attribution in
  the shader header). Showcase assets/submodules excluded.
- **sdegenaar/liquid_glass_widgets** — MIT. Physics jelly concept
  (1D squash/stretch, volume-preserving, spring overshoot on press
  only) ported as Theme `springJelly`/`jellyDamping`/`jellySquash`
  tokens and press transforms on PillButton/ToggleTile. Panels keep
  zero-overshoot springs. Reduce Motion disables it.
- **ybouane/liquidglass** — reference only (README/npm claim MIT but
  no LICENSE file in repo, so no code copied). Used as ingredient
  checklist: blur, refraction, chromatic aberration, edge highlight,
  multi-light, Fresnel, micro-distortion, bevel/dome, rim, shadow,
  saturation/tint. Second fill light, bevel band and faint caustic
  added from this checklist, kept faint so the rim never closes into
  a chalk ring.

## Evaluated, not used

- shuding/liquid-glass (MIT) — SVG-filter displacement, CPU cost,
  Chromium-oriented; not needed.
- BarredEwe/LiquidGlass (MIT) — Swift/Metal capture architecture only,
  weakest optical model.
- bilalgursen/liquid-glass (MIT) — strong WebGL2 lens + damped
  springs; kept as future reference.
- rdev/liquid-glass-react (MIT) — parameter/API reference.
- Kyant0/AndroidLiquidGlass (Apache-2.0) — clean lens decomposition;
  future reference.
- QmDeve/AndroidLiquidGlassView (MIT per README) — velocity
  squash-and-stretch reference.
