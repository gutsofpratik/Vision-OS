# Vision OS icon theme — MacTahoe (locked Dec 18, 2026)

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
- `aliases.tsv` is the **single source of truth** for `org.glassos.*`
  aliases (20 shipped apps + Installer + Launchpad/AppMenu +
  Downloads + Trash = 25 rows) → generic upstream `apps/*` names
  (Downloads/Trash keep their correct `places/*` names).
  `install-theme.sh` installs exactly those rows, fails the build
  on a missing target, and carries no hard-coded overrides. Each
  alias is a symlink in **both** `MacTahoe/apps/scalable/` and
  `hicolor/scalable/apps/` → the same repo artwork (Dec 20, 2026
  VM fix: no in-house tiles — those were deleted Dec 19 — but
  hicolor is the fallback every resolver walks, incl. Qt without a
  platform theme and Store/AppStream stock lookup; without it
  `org.glassos.*` resolved only when MacTahoe-dark inheritance was
  walked end to end, which is what failed in the VM).
  MacTahoe-light/-dark are complete themes: full upstream
  `index.theme` (only Name/Inherits rewritten) plus a base-theme
  symlink for every listed directory the variant did not
  recolour-copy, upstream-install shape; dark `places/scalable`
  is the whole merged dir with dark trash swapped in, not trash
  alone. Folders/mimetypes/devices/actions/status come from the
  theme itself. Targets were verified against the pinned
  tree (`src/` + `links/` merged) Dec 19, 2026; wrong-category and
  named-third-party targets (elisa, org.gnome.Notes/Loupe/Weather,
  gnome-todo, synaptic, file-roller, places/folder,
  devices/drive-harddisk, preferences-system-time,
  accessories-dictionary, info) were replaced with generic names.
- **Finder decision (Pratik, Dec 19, 2026 — made once, do not flip
  back):** Files aliases to `apps/file-manager`, the Finder-style
  two-tone face, per his instruction "in finder u need to add finder
  icons". This supersedes the earlier rule that Apple-trademark
  glyphs are not aliased for Vision apps, for this one Dock/Files
  app icon only. The Dock Apps/Launcher cell uses the generic
  `apps/view-app-grid` dot grid (never a rocket glyph) and is
  labelled "Apps", not "Launchpad", in tooltips/a11y. GPL-3.0 covers
  the artwork licence; it does not clear Apple trademarks —
  residual exposure also exists because the full upstream theme
  ships Apple glyphs under upstream names for third-party apps.
  Pruning those names at install time is a packaging option for
  Pratik, not recreation work.
- Store + Activity Monitor use the MacTahoe repo's own icons
  (Pratik, Dec 20, 2026: "Or ye kaunsa sasta icon use kr rahe ho
  bhai activity monitor and app store why don't we are using
  from the GitHub app icon repo?"): the in-house overrides
  (`overrides/apps/scalable/org.glassos.{Store,ActivityMonitor}.svg`,
  Dec 19-20) read cheap next to the repo Dock icons and were
  deleted. Store aliases to `apps/softwarecenter`
  (upstream `src/apps/scalable/softwarecenter.svg`, the repo's
  blue App Store squircle) and Activity Monitor to
  `apps/utilities-system-monitor` (upstream
  `src/apps/scalable/utilities-system-monitor.svg`, the repo's
  activity-graph squircle) — same full-bleed squircle grid and
  optical size as the neighbouring repo icons, no in-house
  artwork anywhere in this theme. Every surface (Dock,
  Launcher, Search, Store listing, window/taskbar) resolves the
  same `org.glassos.*` theme name, so the alias is the single
  source at all sizes. Like the Finder decision above, this is
  Pratik's explicit call to use the repo icon as-is.
- Photos + Text Editor (Dec 20, 2026, batch10 Dock P1):
  Photos aliases to `apps/photo` (the repo's Photos flower;
  the old `accessories-image-viewer` lens jar and the QA
  fixture's Loupe magnifier read cheap next to the repo
  neighbours — same repo-icon-as-is call as Store/Activity
  Monitor) and TextEditor to `apps/text-editor` (the repo's
  T| tile; `accessories-text-editor` was near-blank lined
  paper). Dock QA fixtures (`Dock.qml` qaPinned,
  `run-desktop-proof.sh`) now use the alias targets exactly,
  so harness shots cannot drift from the installed mapping.
- Calendar + Translate + Reminders (Pratik, Dec 26, 2026):
  Calendar was `calendar-blue-31`, which upstream links to
  `google-calendar` — literally Google Calendar's multicolour
  31. It now aliases to `apps/calendar`, the repo's macOS-style
  white page with red weekday and black date (generic
  weekday/date artwork, no Apple logo glyph; Pratik's explicit
  macOS-Calendar-style call, same repo-icon-as-is precedent as
  Files/Store/Photos). Translate was `translator`, chaining to
  `preferences-desktop-locale` — a UN emblem on a blue tile
  fading to black at the bottom ("unnecessary black fading");
  it now aliases to `apps/gtranslator`, the repo's A/character
  speech-bubble tile with no brand mark and no black fade.
  Reminders was `stock_tasks`, a blank clipboard page with a
  black page-curl fade that read as Notes; it now aliases to
  `apps/planner`, the coloured-dot list. Launcher/Search QA
  fixtures use the same targets. Full 21-app audit Dec 26:
  every other shipped icon kept (correct identity, one
  MacTahoe family, clean at 48/32px); Disks keeps `partitions`
  (disk-usage pie) because the repo's drive alternatives carry
  the Apple logo (`gnome-disks` chain) — flagged, not aliased.
- Other Apple-trademark glyphs in the repo are still not aliased:
  Apple-logo drive (gnome-disks/gparted/partitionmanager —
  Disks uses `partitions`), Intel-logo info icons (About uses
  `help-about`). Note: the full upstream theme still contains
  those glyphs under their upstream names for third-party apps.
- Default theme: `MacTahoe-dark` (dark appearance) via
  `profile/airootfs/etc/xdg/kdeglobals` + GTK settings; light
  appearance should switch to `MacTahoe-light` (shell/settings wiring
  is main-integrator follow-up).
- Verify: `scripts/check-icon-theme.sh` (simulated package install +
  alias/coverage audit), dock proof `screenshots/dock-mactahoe.png`.
  ISO rebuild is the main builder's step.
