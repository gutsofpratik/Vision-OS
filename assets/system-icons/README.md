# Vision OS system icons

One vocabulary for every small glyph: menu bar, Control Centre,
Settings sidebar, toolbars, dialogs, notifications, status.
**System symbols are Phosphor Icons (MIT)** — pinned vendored subset
in `phosphor/` (see `phosphor/README.md`, `phosphor/LICENSE`,
`phosphor/manifest.json` for version/commit/hashes). App icons stay
MacTahoe (GPL-3.0) only; the two sets never mix.

- `manifest.json` — Vision name → Phosphor glyph + freedesktop
  symbolic name column, weight rule. (No longer maps to MacTahoe
  symbolic.)
- Runtime: one component, `apps/glass-ui/qml/GlassIcon.qml`
  (`name`/`weight`/`color`/`size`, SVG from Qt resources, tinted via
  MultiEffect over placeholder-white fills). Shell imports it as
  `GlassUI.GlassIcon`; the old shell `SystemIcon.qml` Canvas set is
  deleted. Unknown name = loud magenta `?` fallback + console
  warning, never a quiet ring.
- Weight rule: 16px bold resting / fill status+selected+chips;
  20px bold, fill ON; 24px+ regular, fill emphasis.
- `stage` / `backup` / `capslock` remain original in-house glyphs
  (`phosphor/vision/`), per spec §3.
- `svg/` + `generate_system_icons.py` are the retired in-house
  outline set, kept only as history; nothing loads them.
