# Glass first-party apps — packaging plan

Status: **plan + skeletons, compile-verified.** glass-ui + 10 apps +
glass-shell exist as skeleton code with PKGBUILDs and, as of Dec 17 2026,
compile/install/qmllint/offscreen-smoke clean on Ubuntu Qt 6.4.2
(`scripts/check-compile.sh`; shell in plain-window fallback, no Qt6
LayerShellQt on noble). Remaining prototype apps still live only in the
`glass-os-prototype` web space. Nothing is in the ISO list yet — a
package joins `packages.x86_64` only after Arch build + VM checklist. This doc fixes naming,
package shape, and build order so app code lands into a system instead
of a pile. macOS-first flows/naming, original artwork only.

## Principles

- **One package per app**, plus shared libraries. A broken Calculator
  update must never block Files. Metapackage `glass-apps` (in
  `packaging/glass-apps/`, skeleton) pulls the set for the ISO; users
  can remove individual apps.
- **Same monorepo pattern as glass-shell**: source under `apps/<name>/`,
  PKGBUILD under `packaging/<pkgname>/` building in place, published to
  the local `[glassos]` repo by `scripts/build-local-repo.sh` (to be
  extended per package as each lands — it builds glass-shell only today).
- **Qt 6/QML + C++**, one shared design-system library so glass material,
  13px density, springs, and menu grammar exist exactly once.
- **Honest labelling**: an app ships when it works; interim KDE
  placeholders in `packages.x86_64` are replaced one-for-one and removed
  from the ISO list in the same commit, never silently kept.

## Package map

| Package | Contents | Replaces (interim) | Order |
|---|---|---|---|
| `glass-ui` | shared QML/C++ design system: Theme, glass controls, grouped lists, preferences (skeleton, compile-verified; icons runtime pending) | — | 1 |
| `glass-shell` | menu bar, Dock, launcher, search, control centre, lock (exists, compile-verified in fallback mode; layer-shell untested) | — | done* |
| `kwin-effect-glass` | SDF refraction effect (skeleton, uncompiled) | stock KWin blur | done* |
| `glass-files` | Finder-like Files skeleton: unified toolbar, sidebar, Get Info, real dir model (Quick Look/B1 power pending) | dolphin | 2 |
| `glass-settings` | System-Settings-like skeleton: Appearance wired, search-to-row (permission ledger pending) | (none in ISO yet) | 3 |
| `glass-terminal` | skeleton: shell commands via QProcess, PTY/tabs pending (labelled) | konsole | 4 |
| `glass-text` | skeleton: real load/save, word count; portal dialogs/tabs pending | kate | 4 |
| `glass-photos` | skeleton: real ~/Pictures scan, grid + viewer; albums/edit pending | gwenview | 5 |
| `glass-archive` | skeleton: unzip/tar/7z list + extract, exact tool errors | ark | 5 |
| `glass-documents` | PDF/office viewer | okular | 5 |
| `glass-calculator` | skeleton: own expression parser, memory, tape | kcalc | 5 |
| `glass-screenshot` | skeleton: full/window/region via spectacle; portal/annotate/OCR pending | spectacle | 5 |
| `glass-monitor` | skeleton: real /proc memory + process list, quit process | plasma-systemmonitor | 5 |
| `glass-store` | skeleton: lanes + dry-run contract, installed-Flatpak list; no installs performed | — | 6 |
| `glass-apps` | metapackage: depends on the above set | — | last |

\* skeleton exists; shell compile-verified in fallback mode, KWin effect never compiled — see their READMEs.

Later waves (prototype D1/D2/E parity, order by daily-driver value):
calendar, reminders, contacts, mail, messages, browser shell, music,
podcasts, weather, maps, clock, passwords, backup, continuity, flows,
home, wallet, developer tools. Each gets a `glass-<name>` package when
its code starts, not before — no empty packages claiming apps.

## Per-app package contract

Every `glass-*` app package must provide:

1. `PKGBUILD` + `.SRCINFO` in `packaging/<pkgname>/`, monorepo build,
   `license=('GPL-3.0-or-later')` (original code), version synced with
   the app's CMake project version.
2. Binary `/usr/bin/glass-<name>`, desktop file
   `/usr/share/applications/org.glassos.<Name>.desktop` (reverse-DNS id,
   macOS-quiet `Name=` like "Files", never "Glass Files Manager Pro").
3. Original icon from the one icon system (C-pass concepts), installed
   to the hicolor theme at 16–256px + scalable SVG. No Apple/Microsoft
   artwork, no clone packs — same line as everywhere else.
4. AppStream metainfo (`org.glassos.<Name>.metainfo.xml`) so the store
   and software centres can describe it honestly, screenshots included
   only once real.
5. Dependencies declared, not assumed: `depends=('glass-ui' 'qt6-base'
   'qt6-declarative' ...)` plus the real backend (e.g. `glass-files`
   → `kio` only if actually used; prefer portals + own code).
6. Config under `~/.config/glassos/<name>/`, data under
   `~/.local/share/glassos/<name>/`; migration on upgrade, never
   clobber user data in `post_install`.
7. i18n from day one: `qsTr()` strings, English/Hindi/Marathi/Hinglish
   catalogues matching the prototype language packs.
8. Accessibility hooks: roles/labels on interactive elements, Reduce
   Transparency/Motion honoured via `glass-ui`, keyboard path for
   every pointer action.

## Build & repo flow (target state)

```sh
# Arch host, normal user:
./scripts/build-local-repo.sh   # builds every packaging/*/PKGBUILD that
                                # has landed, repo-add into repo/glassos
sudo ./build.sh                 # ISO from profile + [glassos] repo
```

`build-local-repo.sh` currently hardcodes glass-shell; extend it to loop
`packaging/*/` when the second package is ready to build (kwin-effect-
glass is first candidate, after its compile checklist passes). A package
enters `profile/packages.x86_64` only after it builds AND runs in the
VM checklist — commented-out lines with the reason until then, same as
Waydroid/Darling today.

## What not to do

- No mega-package with all apps in one binary (update blast radius).
- No vendored KDE app rebranded as Glass (placeholders stay labelled).
- No app in the ISO list before it compiles; no screenshot in the store
  that the real app cannot reproduce.
- No Windows naming/flows sneaking back via package descriptions
  (no "Control Panel", "Explorer", "Task Manager" — Activity Monitor).
