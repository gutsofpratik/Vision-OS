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
