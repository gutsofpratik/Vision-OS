# VisionGlass — Aurorae decoration for foreign windows

Original SVG art (GPL-3.0-or-later, no Apple/Microsoft assets) giving
non-Glass windows the mac window chrome: translucent dark glass
titlebar, 12px rounded corners, soft shadow, and exactly three discs
on the left — red close, yellow minimise, green maximise/restore —
with glyphs on hover/pressed and grey discs on inactive windows.
Disc size/gap match first-party `TrafficLights.qml`: 12px discs,
8px gaps (20px button cells, `ButtonSpacing=0`).

Installed by `glass-shell` to `/usr/share/aurorae/themes/VisionGlass/`
and selected in `profile/airootfs/etc/xdg/kwinrc`:

```ini
[org.kde.kdecoration2]
library=org.kde.kwin.aurorae.v2
theme=__aurorae__svg__VisionGlass
ButtonsOnLeft=XIA
ButtonsOnRight=
```

Note the theme value: Aurorae SVG themes are addressed in kwinrc as
`__aurorae__svg__<FolderName>`, not the bare folder name — a bare
`theme=VisionGlass` does not resolve (verified against Plasma
look-and-feel defaults and KWin support-info output for other
Aurorae themes). The engine itself is Arch package `aurorae`
(added to `glass-shell` depends and the ISO package list).

## Breeze fallback

If Aurorae fails to load on a given KWin build, foreign windows must
not lose chrome. Revert the kwinrc section to the previous known-good
values (Breeze ships in the ISO package list):

```ini
[org.kde.kdecoration2]
library=org.kde.breeze
theme=Breeze
ButtonsOnLeft=XIA
ButtonsOnRight=
```

## Files

- `decoration.svg` — 9-slice frames: `decoration`,
  `decoration-inactive`, `decoration-opaque`,
  `decoration-opaque-inactive`, `decoration-maximized(-inactive)`
  centers, and the blur `mask`.
- `close.svg` / `minimize.svg` / `maximize.svg` / `restore.svg` —
  the only button files, so no other button can appear. Each carries
  `active/hover/pressed/inactive/hover-inactive/pressed-inactive/
  deactivated/deactivated-inactive` `-center` states.
- `VisionGlassrc` — layout; geometry is documented at its top and
  must stay in sync with the SVG element sizes.
- `metadata.desktop` — plugin name `VisionGlass` (folder, rc and
  metadata names must match for Aurorae to find the theme).

## Known limits / uncertainties (honest list)

- **Harness-verified, VM proof still owed.** Dec 20 2026: real
  Firefox 162 + xterm windows under KWin (5.27 X11 harness, the
  sandbox has no KWin 6.8) rendered this theme with exactly three
  12px discs left, 8px gaps, nothing right, maximised Firefox
  keeping its titlebar (`screenshots/compat-firefox-traffic-
  lights-20261220.png`). That run also caught the discs rendering
  at 20px touching: each button state now carries a transparent
  20x20 cell rect so KSvg bounds are the cell, not the disc.
  Rendering under KWin 6.8 Wayland (the ISO's version, Aurorae
  v2 plugin) still needs the VM boot check: glyphs on hover, grey
  when inactive, shadow not clipped.
- **Blur mask form.** Aurorae docs say "provide an element named
  `mask`"; whether the engine wants a single element or a
  `mask-*` 9-slice frame is not stated. This theme provides both
  readings at once (`<g id="mask">` wrapping `mask-*` children).
  If blur does not engage, the titlebar is still translucent over
  the stock blur/glass effects; worst case it reads as flat tint.
- **Hover glyphs are per-disc, not cluster-wide.** macOS shows all
  three glyphs when hovering any disc; Aurorae hover state is
  per-button, so only the hovered disc shows its glyph. First-party
  Glass apps keep the cluster behaviour via `TrafficLights.qml`.
- **Static dark glass.** Aurorae themes cannot follow the shell's
  light/dark + Clear/Tinted appearance, so the titlebar is always
  the dark translucent variant (the profile default appearance).
  Light-mode foreign titlebars will read dark until/unless a
  `VisionGlassLight` sibling theme is switched by the shell.
- **Maximised windows** are borderless in the profile
  (`BorderlessMaximizedWindows=true`), so `decoration-maximized`
  only matters if a user turns that off.
- Frame element sizes assume Aurorae/KSvg FrameSvg native-size
  semantics (corners/sides at native size, top/bottom/center
  stretched). All fills are flat tints with hairlines, so a
  different margin interpretation degrades to a slightly wider or
  narrower shadow, not seams or stretched art.
