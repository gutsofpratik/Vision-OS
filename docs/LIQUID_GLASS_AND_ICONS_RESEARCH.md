# Liquid Glass + Icons — research handoff for the shell polish team

Research date: 2026-12-19. Trigger: Pratik judged
`desktop-rebuild/desktop-dark.png` — plain folder for Finder/Files, no
App Menu icon in the Dock, flat Dock glass — and reported many icons
broken across the OS. This doc is the spec; implementation belongs to
the shell polish / Liquid Glass teams. Original implementation only:
no Apple assets, fonts, wallpapers or glyphs are used or recommended.

## Locked decisions (do not relitigate)

1. **MacTahoe = APP icons only** (Pratik, Dec 18 lock + Dec 19
   correction). `vinceliuice/MacTahoe-icon-theme`, GPL-3.0, no
   recreation work. It does **not** cover system/status/menu-bar
   symbols — those are §3.
2. **System symbols = Phosphor Icons (MIT)** — recommendation of this
   research, §3. Vendor a pinned subset; do not depend on npm.
3. Naming law unchanged: menu bar reads **Vision** only (verified in
   current `shell/qml/MenuBar.qml`; the screenshot's "Glass OS" label
   is stale, pre-rename), lock screen has zero Vision text, full
   "Vision OS by Open Horizon Lab" only in About.

## 1. App icons — MacTahoe upstream verification

- Upstream HEAD **equals our pin**: `839848b9a8a38a92a6936e30c4abe35cc6f2546d`
  (2026-09-10, merge PR #54), verified live 2026-12-19 via
  `git ls-remote` + repo page. 86 commits, not archived, GPL-3.0
  (`COPYING`/`AUTHORS` shipped by `packaging/glass-icon-theme`).
  **No pin bump needed.**
- Structure: `src/` (actions, apps, categories, devices, emblems,
  mimes, places, preferences, status…) + `links/` symlink alias
  layer. Our `install-theme.sh` copies data only (upstream
  `install.sh` never runs), builds `MacTahoe` + inheriting
  `-light`/`-dark` variants. Folder-colour variants in upstream
  `colors/` are not shipped — blue default only.
- Alias layer: `assets/icon-theme-src/aliases.tsv`, 22 entries
  (20 shipped apps + Downloads + Trash), installed as symlinks into
  `MacTahoe/apps/scalable/org.glassos.*.svg`. `install-theme.sh`
  fails the build if an alias target is missing — alias additions
  are build-gated, never silent.

### Finder/Files + App Menu (the screenshot gaps)

Status at research time: a parallel team has already landed the
first cut — `install-theme.sh` overrides
`org.glassos.Files → apps/scalable/file-manager` and adds
`org.glassos.Launchpad` + `org.glassos.AppMenu →
apps/scalable/view-app-grid`; `shell/qml/Dock.qml` inserts a
synthetic Launchpad entry at Dock position 2 (right after Files,
mac order) toggling the Launcher. Polish team must verify/finish:

- [ ] **One source of truth.** `aliases.tsv` still says
  `Files → places/folder` (the plain folder in the screenshot) and
  has no Launchpad/AppMenu rows, while `install-theme.sh` hard-codes
  the overrides. Move the final mapping into `aliases.tsv`, delete
  the installer override block. Two sources will drift again.
- [ ] **Trademark call, made once, explicitly.** `file-manager` in
  this theme is the Finder-style two-tone face. Earlier rule said
  Apple-trademark glyphs are not aliased for Vision apps; Pratik's
  Dec 19 instruction ("in finder u need to add finder icons") is the
  newer order for the Dock/Files app icon. Record the decision in
  `assets/icon-theme-src/README.md` so the next team does not flip
  it back. GPL covers the artwork licence; it does not clear Apple
  trademarks — residual exposure also exists because the full
  upstream theme ships Apple glyphs under upstream names for
  third-party apps. Pruning those names at install time is a
  packaging option for Pratik, not recreation.
- [ ] Label the Dock cell **"Apps" or "Launcher"** in tooltips/a11y
  if "Launchpad" naming is judged too close; icon is the generic
  `view-app-grid` dot grid, never a rocket glyph.
- [ ] Dock Downloads/Trash hard-code
  `file:///usr/share/icons/MacTahoe/...` paths, bypassing the
  `org.glassos.Downloads/Trash` aliases and theme variants. Resolve
  through the one resolver (§4) like every other cell.
- [ ] QA pinned set in `Dock.qml` must match live aliases exactly
  (it currently does for Files/Launchpad); screenshots judged on QA
  paths must equal what a real session resolves.

### Dock core set (current, keep)

Files `file-manager` · **Apps/Launcher `view-app-grid`** · Settings
`preferences-system` · Terminal `utilities-terminal` · Text Editor
`accessories-text-editor` · Calculator `accessories-calculator` ·
Photos `org.gnome.Loupe` · Store `synaptic` · Activity Monitor
`utilities-system-monitor` · ≤3 recents · separator · Downloads
`folder-download` · Trash `user-trash` (+full/dark variants).
Pinned list lives in `shell/src/appsmodel.cpp` `AppsModel::dock()`;
icon comes from each app's `.desktop` `Icon=org.glassos.*`.

## 2. Broken-icon audit (shell + 20 apps)

Pratik is right; it is systemic. Four parallel icon systems have
drifted apart, unknown names silently render as an **empty ring**,
and every app still ships a rejected in-house hicolor tile that
surfaces whenever the theme does not resolve. Unicode-as-icon is
mostly cleaned up; current breakage = missing names, wrong
semantics, letter tiles, resolver gaps.

### Systemic (~30)

| Where | Problem | Fix |
|---|---|---|
| `assets/icon-theme-src/upstream/` | Absent (only README+aliases.tsv); alias targets unverifiable in-repo, local QA gets no theme → letter tiles | Fetch pinned upstream in dev too |
| `scripts/check-icon-theme.sh` | Expects hicolor aliases `install-theme.sh` deliberately stopped creating → always fails; README still claims hicolor linking | Fix check + README to match installer; add Files/Launchpad assertions |
| `apps/*/data/org.glassos.*.svg` ×20 + `.png` ×20 | Rejected in-house tiles in hicolor win whenever MacTahoe absent/not first; PNGs installed by no CMakeLists (dead); no metainfo `<icon>` → AppStream stock fallback | Delete tiles+PNGs; MacTahoe alias is the only app icon; add `<icon type="stock">org.glassos.*</icon>` |
| `aliases.tsv` wrong category | About→`apps/info`, Clock→`preferences-system-time`, Disks→`devices/drive-harddisk`, Translate→`accessories-dictionary` | MacTahoe `apps/*` equivalents (verify in pinned tree) |
| `aliases.tsv` third-party identity | Music→`elisa`, Notes→`org.gnome.Notes`, Photos→`org.gnome.Loupe`, Reminders→`gnome-todo`, Store→`synaptic`, Weather→`org.gnome.Weather`, Archive→`file-roller` | Generic MacTahoe `apps/*` category icons, not named-app icons |
| `shell/src/appsmodel.cpp` `resolveIcon` | Only `apps/scalable`-style dirs → `places/devices/mimes/actions` names never resolve (letter tile); dark-first lets `apps/32` recolours beat full-colour; hard-coded `/usr/share`, no XDG/`~/.local`, no breeze inheritance; cache cleared only on reload | One freedesktop resolver (theme + inheritance + all contexts) or QIcon/KIconLoader |
| `shell/data/glass-shell.desktop` | `Icon=glass-shell` — no such icon anywhere | MacTahoe alias or original Vision mark |
| `shell/data/icons/{folder,trash,downloads}.svg` | Never referenced, rejected style | Delete; Dock stacks use MacTahoe `places/*` |
| `assets/system-icons/` 58 SVGs + manifest | Never installed/loaded; manifest maps to MacTahoe symbolic (contradicts app-only lock); Canvas copies drifted | Replace with Phosphor (§3), repoint manifest |
| `SystemIcon.qml` (44 names) vs `GlassIcon.qml` (80) | Diverged vocabularies; same name ≠ same glyph (`share`, `music`, `accessibility`, `stage`, `mirror`); unknown name → quiet ring, no warning. `globe` draws inner circle, not meridian | One shared Phosphor set; unknown name loud in dev |

### Shell + glass-ui (~38 sites)

Unicode leftovers: MenuBar/GlassWindow `‹ ↶ ↷` (redo coloured by
`canUndo`, not `canRedo` — wrong state), menu `✓`, TrafficLights
`× − +`, EmptyState `○`, GlassAlert `!`, GlassDialog `◉`.
Wrong semantics: MenuBar Display=`brightness`, Nearby=`share`
nodes, VPN has no icon, "Time Machine" tooltip (trademark);
SearchOverlay calculator=`info`, files=folder; WidgetsPanel weather
always `sun`. Duplicates: ControlCentre local `Glyph` set,
LockScreen/MenuBar local Canvas, GlassChevron third chevron.
Hard-broken: notification app icons (only absolute paths accepted;
freedesktop `app_icon` is a name → everything shows `bell`), Stage
recents blank tiles, Dock/Launcher letter tiles on resolver miss,
Wallpaper stacks line-icons vs Dock colour stacks.

### Per-app counts + worst offenders

About 5 · Archive 3 · Calculator 9 · Calendar 5 · Camera 4 ·
Clock 4 · Disks 7 · Files 10 · Monitor 4 · Music 8 · Notes 8 ·
Photos 9 · Reminders 6 · Screenshot 5 · Settings 15 · Store 7 ·
Terminal 5 · Text 5 · Translate 6 · Weather 5.

- **Photos**: EmptyState `map/video/people/duplicates` don't exist
  in GlassIcon → empty ring; 31-kind local `Icon` component.
- **Music**: 28-kind local `Icon`; Artists=`mic`, Radio empty=`clock`.
- **Files**: no mimetype icons (extension letters `PDF`, `</>`);
  Open-With letter tiles despite backend `icon` field; Tags=`info`.
- **Settings**: 9 of 31 panes fall through to generic gear
  (General, VPN, Family, Apps, Passwords, Trackpad, Devices,
  Security, Advanced); Notifications list = 18 letter tiles incl.
  eliminated apps.
- **Reminders**: flag = `star` everywhere. **Screenshot**:
  undo/redo = chevrons. **Text**: Save = `check`. **Translate**:
  Paste = `copy`, Listen stop = mute. **Disks**: First Aid =
  `heart`, Unmount = `download`. **Calculator/Notes**: text-glyph
  toolbars (`ƒ(x) 01 ⇄ ⇥`, `Aa ▦ B/I/U/S`).
- **Store**: icon resolution hicolor-only → letter tiles; category
  glyphs generic/wrong.

Fix order: (1) one resolver + MacTahoe app/mime/places only, delete
hicolor tiles/PNGs/dead SVGs, restore upstream, fix check script;
(2) one Phosphor symbol set replacing SystemIcon + GlassIcon +
ControlCentre Glyph + Music/Photos/Camera/About/Calculator/
Calendar/Clock/Screenshot/PaneIcon local Canvases; (3) per-app
semantic swaps above; (4) remaining unicode.

## 3. System icons — Phosphor (MIT), separate from MacTahoe

Tahoe's system language is solid, rounded, medium-weight
silhouettes (white glyph on blue circle in Control Centre, solid
fan/battery/moon in menu bar, white glyph on coloured rounded
square in Settings). Current in-house set is outline-only
(24-grid, 2.0 stroke = 1.33px at 16px, no filled/selected variant,
no level variants) — that thinness is part of why chrome reads flat.

**Adopt Phosphor Icons** (github.com/phosphor-icons, **MIT**, all
weights): 1,512 icons × thin/light/regular/bold/fill/duotone,
designed at 16px, filled paths on a 256 grid, true fill+bold+
regular of every glyph (state change = weight swap), wifi/battery/
speaker/bluetooth level variants. Closest legal match to the solid
rounded register. Runner-up Fluent UI (MIT, best optical sizes,
but reads Windows instantly). Rejected: Lucide/Tabler (outline
web language), Material Symbols (Google identity, no 16 optical),
Papirus (GPL/CC-BY-SA/LGPL mix), Breeze (LGPL, KDE identity),
SF Symbols and clones (Apple SDK licence, Apple platforms only —
wrapper repos being MIT does not licence the glyphs; do not use).

### Spec

- Native 256 viewBox filled paths; never convert to strokes or
  redraw. Effective weight: regular 1.0px@16, bold 1.5px@16.
- **16px** menu bar / sidebar / Settings chip / menu items: `fill`
  for status/selected/chips, `bold` resting. Never regular at 16.
- **20px** toolbar / Control Centre tile (28–32px circle): `bold`
  resting, `fill` ON (white on blue).
- **24px** dialogs/empty states: `regular`, `fill` emphasis.
- Single-colour tint via `color`; no duotone in system chrome.
  Hit areas unchanged (glyph box ≠ hit box).
- Levels are discrete files: wifi-none/low/medium/high/slash,
  battery-empty/low/medium/high/full/charging/warning (+ % text),
  speaker-simple-none/low/high/slash.

### Mapping (Vision name → Phosphor; keep Vision names as API)

search→magnifying-glass · control-centre→**sliders-horizontal**
(replaces two-toggle Apple-feature glyph) · widgets→squares-four ·
wifi→wifi-high/medium/low/none, wifi-off→wifi-slash ·
bluetooth/-slash · battery→battery-full/high/medium/low/empty/
charging · sound→speaker-simple-high/low, mute→speaker-simple-slash ·
focus→moon · brightness→sun-dim · appearance→circle-half ·
bell/-slash · gear→gear (Settings chip gear-six) · lock→lock ·
privacy→shield-check · accessibility→person-arms-spread family
(verify at vendor time) · home→house · recents→clock-counter-
clockwise · downloads→download-simple · folder/file/image/music→
folder/file/image/music-note · trash/star/tag · sidebar→
sidebar-simple · list/grid/columns→list/squares-four/columns ·
share→**export**, nearby→**broadcast** (replace nodes glyph) ·
sort→sort-ascending/descending · filter→funnel · chevrons→caret-* ·
check/x/plus/minus/more→check/x/plus/minus/dots-three ·
edit→pencil-simple · copy · eye/-slash · expand→arrows-out ·
refresh→arrows-clockwise · info/warning/help→info/warning/question ·
user/users/globe · display→monitor · mirror→screencast (never
"airplay" naming) · keyboard/mouse/printer/camera/mic→keyboard/
mouse/printer/camera/microphone · clock/calendar/archive/disk→
clock/calendar/archive/hard-drive · airplane/flashlight/power.
Keep original in-house only: `stage`, `backup`, `capslock`.

### Integration

1. Pin a `@phosphor-icons/core` release; vendor only the mapped
   subset (~46 symbols × bold+fill, +regular for 24px) into
   `assets/system-icons/phosphor/` with its MIT LICENSE; record
   version+hash in `manifest.json`. No npm in build.
2. One component: rewrite glass-ui `GlassIcon.qml` as SVG Image
   (Qt resource) with `name/weight/color/size`; tint via
   MultiEffect colorization (Qt SVG ignores currentColor) or
   placeholder-fill substitution at vendor time. Shell imports it;
   **delete `shell/qml/SystemIcon.qml`** and all local Canvas icon
   components. Keep `name/color` API; add `weight` with size-based
   default. Unknown name = loud dev fallback, never quiet ring.
3. Repoint `manifest.json` from MacTahoe symbolic to Phosphor;
   keep a freedesktop-name column and install subset as a small
   `Vision` symbolic theme `Inherits=MacTahoe` — foreign apps get
   Vision system glyphs first, MacTahoe app icons as fallback.
   Separation preserved at theme level.
4. Finish unicode audit in same pass (Files sidebar, Settings
   PaneIcon chips fill-white-on-colour, EmptyState, alerts).
5. Verify with contact sheet at 16/20/24 dark+light, menu-bar
   strip + CC tile mock, before calling done. Builder-clean is
   not Pratik's verdict.

## 4. Liquid Glass material — recipes

Current state: `Theme.qml` glassAlpha 0.55 → dark glass fill
rgba(0.10,0.10,0.13, ~0.44), chrome ~0.42, wallpaper tint 0.22;
`GlassPanel.qml` = translucent fill + diagonal sheen (white 0.07
dark) + 1px specular top hairline + 3 layered offset shadows;
Dock plate radius 20, panel radius 24 (chip 6, row 9, media 12,
card 14, button 15, capsule 16, panel 18). KWin effect
`effects/kwin-glass/shaders/glass_composite.frag` already implements
SDF bezel displacement (bezelPx 10–18, rimShiftPx 6–14, dispersion
≤1px rim-only, specular arc + 35% counter-arc + Fresnel, inner
shadow) — but rim bend is **not proven** on device (renders stayed
0 in VM; striped-wallpaper test never visibly passed). Screenshot
diagnosis: Dock interior uniform charcoal, rim a uniform hairline
(no specular arc/Fresnel/dark contour), no shadow separation,
menu bar reads as dark strip (sampled ~RGB 30,31,49), wallpaper a
soft low-contrast wash with no edge crossing the Dock — even
correct refraction would be invisible over it.

### P0 — prove the lens before polishing it

1. Striped/edge-rich test wallpaper (original art, ≥2 luminance
   edges ΔL ≥ ~0.18 crossing Dock zone) + DebugSolid magenta-stripe
   pixel-diff. Acceptance: stripes visibly bend/compress inside a
   10–14px rim band, centre sharp and undisplaced, bend follows
   Dock magnification/resize without swimming. No bend = effect
   not running; do not compensate by raising fill opacity.
2. Remove double-tinting: if KWin effect applies tint/blur, QML
   plate fill must drop to near-clear (alpha ≤0.10–0.18 dark) so
   material is one layer, not grey slab over blurred slab. Judge
   clear vs tinted as two named variants, not one muddy middle:
   Clear = wallpaper colour/edges read through, text gets shadow/
   scrim only where needed; Tinted = stronger fill for busy
   backgrounds and Reduce Transparency path (near-opaque 0.97,
   already in Theme — keep, plus firmer border, no sheen/specular).

### Material recipe (per surface: Dock, menu bar, panels, CC, menus)

- **Refraction:** SDF rounded-rect bezel 12px (Dock/panels),
  8px (menus/CC modules); max rim displacement 10px Dock,
  6–8px small surfaces; displacement profile smoothstep from rim
  to centre, zero in centre; dispersion ≤1px at rim only; no
  turbulence/wobble, no rainbow.
- **Blur/saturation:** backdrop blur radius ~18–24px Dock/panels,
  12–16px menus; saturation +15–25% inside glass so wallpaper
  colour lives; brightness lift +2–4% dark, none light. Blur
  must not erase the rim bend — sample displaced UV, then blur
  with small kernel, or blur first and displace the blurred
  result; A/B on stripes and record which.
- **Fill/tint:** dark clear rgba(16,16,20,0.28–0.38) over effect;
  light clear rgba(255,255,255,0.35–0.45); wallpaper-average tint
  ≤0.15 (current 0.22 greys the material). Content cards inside
  panels one step lighter, never opaque grey.
- **Specular rim:** 1px top-left arc highlight white 0.35 dark /
  0.6 light, fading along perimeter by normal·light; counter-arc
  opposite at ~35% strength; Fresnel brightening at corners;
  1px dark outer contour rgba(0,0,0,0.25) outside the highlight
  so plate separates from bright wallpaper. Uniform hairline
  all around = flat tray, fail.
- **Inner shadow:** soft darkening 2–4px inside rim, alpha
  0.10–0.16, sells thickness; stronger at bottom edge.
- **Drop shadow:** one soft shadow, offset y +8–12px, blur
  24–32px, alpha 0.28–0.38 dark; contact shadow y +2 blur 6
  alpha 0.18. Current 3 stacked offset rects band — replace with
  shader/MultiEffect shadow or single blurred plate copy.
- **Corners:** concentric radii — outer = inner + padding
  (Dock plate 20 with 10px padding → icon tile radius 10–12;
  panel 24 → card 14 at 10px inset). Squircle-ish continuous
  corners preferred over circular arcs where shader SDF allows;
  never mix radius families on one surface.
- **Menu bar:** transparent glass over wallpaper, no dark strip:
  fill alpha ≤0.18 dark with blur, bottom hairline only where
  wallpaper edge needs it, text shadow for legibility. Vision +
  app menus left, status right (Phosphor fill 16px, §3).

### Motion

- Springs mostly without bounce (prior study): panel/CC/menu
  present = scale 0.96→1 + fade, spring response ~0.35s damping
  ~0.85; Dock magnification falloff tracks pointer with critically
  damped icon scale, plate width animates same spring so rim bend
  never lags icons; press = gel scale 0.97 + specular shift toward
  press point; Reduce Motion = fades only (84 springs already
  gated — keep audit at 0 ungated). Frame pacing judged on
  Pratik's device, not sandbox.

### Acceptance checklist (polish team, every corner)

Stripes bend at Dock + panel + menu rims · clear/tinted variants
distinct · specular arc moves correctly on light/dark wallpaper ·
no uniform hairline, no grey slab, no banded shadow · concentric
corners Dock/panel/CC/menus · menu bar transparent, Vision only ·
icons: Files = file-manager face, Apps cell present position 2,
system symbols Phosphor fill/bold, zero letter tiles/empty rings
in shell+20 apps · Reduce Transparency/Motion paths intact ·
screenshots dark+light over edge-rich wallpaper sent to Pratik —
his screen is the verdict, builder-clean is not.
