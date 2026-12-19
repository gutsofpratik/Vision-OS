# Phosphor system icons (vendored subset)

System/status/menu-bar symbols for Vision OS, per
`docs/LIQUID_GLASS_AND_ICONS_RESEARCH.md` §3. App icons are MacTahoe
only; this set never covers apps.

- **Library:** Phosphor Icons, `@phosphor-icons/core` **v2.0.8**
  (commit `d42782b2abe747d904b971ccab48b182a1455f86`), **MIT** —
  see `LICENSE` in this directory. No npm in the build.
- **Subset:** only the glyphs the Vision name map needs
  (`manifest.json`: `vision_to_phosphor`, per-file upstream +
  vendored SHA-256), in `bold/`, `fill/` and `regular/`.
  `accessibility` → `person-arms-spread` (verified present in
  v2.0.8). `import` → `download-simple` (`tray-arrow-down` does not
  exist in v2.0.8).
- **Placeholder fill:** upstream `fill="currentColor"` is vendored as
  `fill="#ffffff"` because Qt SVG ignores `currentColor`.
  `GlassIcon.qml` tints the white glyph to the exact `color` via
  MultiEffect colorization. Geometry is otherwise byte-identical to
  upstream (hashes in `manifest.json` prove both sides).
- **Vision originals:** `vision/{stage,backup,capslock}.svg` are the
  three in-house glyphs the spec keeps (24-grid stroke originals,
  same placeholder-white convention).
- **Weight rule:** 16px bold resting / fill for status, selected and
  Settings chips; 20px bold, fill ON; 24px+ regular, fill emphasis.
  `GlassIcon` defaults weight by size; callers pass `weight: "fill"`
  for ON/selected.
- **Re-vendor:** download `assets/<weight>/<glyph>[-<weight>].svg`
  from the pinned tag on GitHub (raw), substitute the placeholder
  fill, refresh hashes. Bump version+commit here and in
  `manifest.json` together.
