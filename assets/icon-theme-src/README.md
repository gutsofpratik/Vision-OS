# Glass OS icon theme — MacTahoe (locked Dec 18, 2026)

Pratik's call: find a GitHub repo that already has icons, mac-related,
premium; "recreation nahi karna hai, mehnat bachao" — locked the first
repo, **vinceliuice/MacTahoe-icon-theme**, confirmed once (do not
re-ask). Hunt notes: `docs/ICON_REPOS.md`, `docs/ICON_REPOS_MAC.md`.

- Upstream clone: `upstream/` (shallow, commit
  `839848b9a8a38a92a6936e30c4abe35cc6f2546d`, 2026-09-10, 164 MB
  incl. cursors/previews — cursors and preview images are NOT shipped).
- License: GPL-3.0 (`upstream/COPYING`), authors in `upstream/AUTHORS`
  (Vince Liuice). Shipping in the ISO incl. commercially is fine:
  license + attribution ship in every theme dir and
  `/usr/share/licenses/glass-icon-theme/`; source of the icons as
  shipped is the upstream repo at the pinned commit plus
  `aliases.tsv` (our alias layer, also GPL-3.0). Icons live in their
  own package (`packaging/glass-icon-theme`), aggregation — shell/app
  code is not forced GPL.
- Upstream `install.sh` is **never executed**. Our
  `packaging/glass-icon-theme/install-theme.sh` copies data files
  (`src/` + `links/` overlay) into `MacTahoe`, and builds
  `MacTahoe-light` / `MacTahoe-dark` as inheriting variants with the
  upstream recolour rules (status `#f2f2f2→#363636` light;
  symbolic/small `#363636→#dedede` + dark trash, dark).
- `aliases.tsv`: `org.glassos.*` (20 shipped apps + Downloads +
  Trash) → upstream icons, also linked into `hicolor/scalable/apps`
  so hicolor-only resolvers find them. Folders/mimetypes/devices/
  actions/status come from the theme itself.
- Apple-trademark glyphs in the repo are not aliased: Finder face
  (all file-manager names), App Store "A" (softwarecenter/discover/
  pamac/mintinstall), Photos flower (shotwell), Tue/1 calendar,
  Apple-logo drive (gnome-disks/gparted/partitionmanager), Intel-logo
  info icons. Generic repo alternatives are used instead (blue
  folder, synaptic box, Loupe, calendar-blue-31, bare drive-harddisk,
  blue "i") — visually verified Dec 18, 2026. No icon was redrawn.
  Note: the full upstream theme still contains those glyphs under
  their upstream names for third-party apps; Glass OS's own apps and
  Dock never reference them.
- Default theme: `MacTahoe-dark` (dark appearance) via
  `profile/airootfs/etc/xdg/kdeglobals` + GTK settings; light
  appearance should switch to `MacTahoe-light` (shell/settings wiring
  is main-integrator follow-up).
- Verify: `scripts/check-icon-theme.sh` (simulated package install +
  alias/coverage audit), dock proof `screenshots/dock-mactahoe.png`.
  ISO rebuild is the main builder's step.
