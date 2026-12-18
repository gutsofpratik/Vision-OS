# Vision OS wallpapers

Original artwork, generated procedurally by
`assets/wallpapers/generate_wallpapers.py` (deterministic, re-runnable).
No Apple/Microsoft artwork, no stock photos, no flat stripes/circles.

## Set (6 concepts × dark/light = 12, 2560×1440)

| Concept | Dark | Light | Character |
|---|---|---|---|
| **First Light** (default) | `glass-first-light-dark.jpg` | `glass-first-light-light.jpg` | Warm dawn fold over indigo |
| Abyss | `glass-abyss-dark.jpg` | `glass-abyss-light.jpg` | Deep teal, cyan crest light |
| Graphite | `glass-graphite-dark.jpg` | `glass-graphite-light.jpg` | Monochrome silver folds |
| Aurora Glass | `glass-aurora-glass-dark.jpg` | `glass-aurora-glass-light.jpg` | Violet + mint glass light |
| Ember | `glass-ember-dark.jpg` | `glass-ember-light.jpg` | Copper/rose warmth |
| Glacier | `glass-glacier-dark.jpg` | `glass-glacier-light.jpg` | Pale cyan ice light |

Each has a `.png` master beside the `.jpg` (quality 92) ship file.
`assets/wallpapers/wallpapers.json` is the machine-readable manifest
(name, appearance, default flag, size, licence).
Preview: `screenshots/wallpaper-contact-sheet.png`.

## Art direction (why they look like this)

- **Soft folds, not shapes:** every fold is a curved ridge field — broad
  luminous shoulder, narrow specular crest, soft shadow trough — light
  rolling over bent glass/silk. Geometry is shared between the dark and
  light member of a pair, so switching appearance feels like the same
  place re-lit, not a different picture.
- **Calm centre, alive edges:** folds fade toward the middle so windows
  and the lock clock (top-centre) stay readable; luminance is richest
  near the top (menu bar) and bottom (Dock) zones, with a slow luminance
  wave along both edges so Liquid Glass rims visibly bend there.
- **No banding:** fine grain dither over every gradient.
- **Light variants are not washed out:** mid-tone colour is kept, crests
  lift toward white, troughs shade grey-blue — white glass glyphs and
  dark text both stay legible.

## Integration notes for the main builder

- Ship the `.jpg` files (masters stay in the repo); the shell package
  installs them to `/usr/share/backgrounds/glassos/`
  (shell/CMakeLists.txt). Settings ▸ Wallpaper offers all 6 concepts
  plus the user's own picture, dark/light variant (auto follows
  appearance), fill/fit/stretch/centre, and a separate lock-screen
  picture when "Use desktop picture on lock screen" is off. Choice
  persists in the shared store `~/.config/GlassOS/glass-ui.conf`
  (`wallpaper/*`, common/glasswallpaper.h); the shell desktop layer
  and lock screen watch that file and re-render live. User pictures
  are copied to `~/.local/share/GlassOS/wallpapers/`. Default: First
  Light, following appearance; procedural art is only the fallback
  when no real picture resolves.
- The striped bend-test wallpaper stays a test asset only — none of
  these replace it for effect verification.
- Regenerate after palette/geometry tweaks:
  `python3 assets/wallpapers/generate_wallpapers.py`
  (rewrites all 12 + manifest + contact sheet; ~minutes on capped CPU).
