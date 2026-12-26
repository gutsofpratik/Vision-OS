# glass-store — Store + Compatibility Centre

Status: **rebuilt Dec 18, 2026 (Store+Compat team); compiles clean
against glass-ui prefix, qmllint 0, offscreen dark+light screenshots in
`screenshots/`. NOT yet in a rebuilt ISO — main builder integrates
(pkgrel bump + profile/metapackage are theirs).**

macOS-first: sidebar Discover / Categories / Installed / Updates /
Compatibility, unified toolbar + traffic lights + fullscreen disc,
13px density, glass chrome via `glass-ui`, original icon.

Real behaviour, nothing seeded/faked:
- Discover: `flatpak search` on configured remotes; detail via
  `flatpak remote-info`; dry-run (`install --dry-run`) before install;
  per-user install/uninstall/update with streamed progress %, cancel,
  and verbatim flatpak output on success and failure.
- Categories: labelled remote searches (Create/Work/Develop/Play/Chat/
  Media/Learn/Utilities) — flatpak CLI has no AppStream category
  column here, so results are real remote apps, never a fake catalogue.
- Installed: name/id/version rows, lane badge, leftover scan of
  `~/.var/app/<id>` (files + size) before uninstall, two-step confirm,
  uninstall with `--delete-data`.
- Shared by family (Installed): other local accounts' shared
  app libraries / Flatpak remotes from Settings > Family
  purchase/subscription sharing
  (`/var/lib/vision/family/<user>/*.json`, read on refresh;
  own account excluded, malformed files skipped). App rows
  Find (searches the app id), remote rows Add source
  (real `addRemote`, errors verbatim).
- Updates: `remote-ls --updates` list + `flatpak update --user`;
  system/pacman update is labelled, not faked.
- Compatibility Centre / universal installer: unified routing model
  (`src/compatroute.h`, harness `tests/compatroute_test.cpp`, mirrored
  by `scripts/compat-check.sh`) — lane badge, score/100 + band, score
  factors summing to the score, severity-tagged blockers, alternative
  lane, and gate reasons explaining a disabled Install button (same
  gate list `routeFile()` enforces). Routes for real — Flatpak file,
  AppImage, native ELF, Wine per-app prefix
  (`~/.local/share/glass-compat/wine/<app>`, msi via msiexec),
  `waydroid app install`, bare Mach-O via `darling shell` — and
  refuses score < 40 (kernel anti-cheat, banking/Play Integrity,
  wrong arch, signature-mismatched renames), verdict-only .deb/.rpm
  and split-APK bundles, or names the missing lane tool. Darling is
  experimental and CLI-only by structural gate: GUI `.app` and
  `.dmg`/`.pkg` containers are never routed (no fake GUI mac apps),
  only a bare Mach-O CLI binary, only when darling is present.

Build order: `glass-ui` first, then this package
(`packaging/glass-store/PKGBUILD`).

Team-2 pass (Dec 18, 2026): Sources page (list/add/remove Flatpak
remotes, validated name + http(s) URL, trust note); Open (launch) on
Installed; per-app Update on Updates; Install History (verbatim
flatpak history); recent-search chips (persisted, clearable); page
fade/slide, hero float, Get-pill press feedback (reduce-motion
aware). Still missing: screenshots/ratings/reviews (no AppStream
metadata source wired), per-app permissions editor, offline queue.

Team-4 pass (Dec 18, 2026 — Pratik: real Arch apps in Store, all
updates in Store, all Arch updates in System Update): Arch lane
(`pacman -Ss` search merged with Flatpak, repo-labelled; AUR via
`aur:` prefix + yay/paru when present, labelled unsupported;
`pkexec pacman -S --needed`/`-R`, `-Sp` dry-run); Updates = Arch
(checkupdates) + Flatpak in one list, Arch rows route to the new
System Update page (all Arch + AUR updates, read-only check,
snapshot-first `pacman -Syu`, explicit confirm without snapper,
cancel refused mid-transaction, no forced reboot). Audit fixes:
flatpak `--user` consistency, multiword search term splitting,
pacman/checkupdates exit-code semantics, invented catalogue scores
removed, `+`/`@` in package names, https-only Flatpak sources,
`.pkg.tar.*` compat lane, .deb/.dmg verdict-only (canRoute false),
AppImage FUSE check. `GLASS_STORE_PAGE=<page>` env opens a page for
QA screenshots. Builder needs: polkit + pacman-contrib + snapper
(+ AUR helper decision) in profile/PKGBUILD depends.

Debugging team 2 (Dec 18, 2026): fixed display-tail truncation
(20k) corrupting parsing of large installed/search/update lists
(full parse buffer kept separately), AUR install running
`--noconfirm` with no PKGBUILD review chance (now refused,
backend-pending review sheet, labelled in the status line),
leftover-data scan offered for Arch packages, uninstall confirm
state colliding across sources, empty states claiming
"up to date / nothing installed" while a check was still running.
Still missing (backend-pending): AppStream screenshots/ratings/
reviews, per-app permissions editor, offline queue, AUR review.

Polish8 team3 (Dec 18, 2026): GET now opens an install-confirm sheet
(name/version/source/remote/appId, description, per-source terms:
Arch = admin auth + never partial upgrade, AUR = builds from source
community-maintained, Flatpak = per-user from the named remote) with
Cancel / Review Install (dry-run) / Install — real Arch+Flatpak
backend untouched. Expanded result detail fades in with the existing
height spring instead of popping. Remove keeps its two-step inline
confirm; no dialog forced onto Open/launch.

AppStream pass (Dec 18, 2026): `src/appstream.{h,cpp}` parses local
AppStream metadata and merges it into every pacman/Flatpak/AUR row
(results, installed, updates, system updates): display name (package
name kept), summary/long description, developer, licence, homepage,
categories, keywords, icon, screenshots with captions, release
version, metadata origin/source file. Sources: metainfo/appdata dirs
(XDG + Flatpak exports), Flatpak catalogs
(`{user,system}/flatpak/appstream/<remote>/<arch>/active/appstream.xml[.gz]`,
icons resolved from the sibling `icons/` tree), and app-info caches
(`/var/cache/app-info/{xmls,yaml}`, `/usr/share/app-info/...` — the
Arch `appstream-data` package lands there). Both XML and DEP-11 YAML
catalogs are parsed (hand-rolled YAML subset: block/flow, quoted,
block scalars, multi-document; no anchors). Gzip catalogs use zlib
when CMake finds it (`GLASS_HAVE_ZLIB`); without zlib they are
counted and named as skipped in Sources > AppStream metadata, which
also shows component/file counts, parse errors and a Rescan button.
Matching is by component id / pkgname / bundle id / desktop-id /
provided binary — never by display name alone. Apps without metadata
keep package data only, with an explicit note in the expanded detail
(no icon/screenshots/categories invented; gradient tile fallback).
Category browsing ranks AppStream category matches first and the
status line reports metadata coverage ("AppStream metadata for X of
Y"); rows without metadata are ranked, never hidden.
`GLASS_STORE_APPSTREAM_DIRS` (colon-separated files/dirs) overrides
the scan for QA fixtures, honoured only under
`GLASS_STORE_TEST_HARNESS=1` (security batch666). Still missing: ratings/reviews (no local
source), per-app permissions editor, offline queue, AUR review.
Builder note: `zlib` should join the PKGBUILD depends so gzip
catalogs parse in the ISO; the app still builds/runs without it.

Permissions + offline pass (Dec 18, 2026): Permissions sheet
(read-only) from Discover detail, the install sheet and Installed —
installed Flatpak shows `flatpak info --user --show-permissions`
humanised (network/sockets/devices/filesystems/bus policy, broad
access flagged: host/home filesystem, all devices, full bus) plus
the user's own overrides (`flatpak override --user --show`, per-app
and global, removals shown as removed); not-yet-installed Flatpak
shows the sandbox declared in `remote-info --show-metadata`, and
says so; Arch/AUR are labelled not sandboxed, never given a fake
permission list. Raw flatpak output stays visible in the sheet; no
editor yet (change via `flatpak override`/Flatseal, as the sheet
says). Offline: connectivity from QNetworkInformation (unknown when
no backend answers — never guessed; `GLASS_STORE_OFFLINE=1/0` QA
override, labelled in Sources); last search/category results and
update/system lists cached in QSettings and restored labelled with
their age (banner + Sources > Connection and cache, clearable);
search/update failures restore the matching cache or say the state
is unknown — never "up to date" on a failed check; a Flatpak stage
failing offline keeps labelled partial Arch results; checkupdates
failure falls back to the local sync DB, labelled possibly stale.
Installs/updates requested offline — or failed with a
network-looking error (heuristic, labelled as one; verbatim output
kept) — queue on disk (Updates > Waiting to retry, deduped,
attempts + last error shown, Retry/Remove): Flatpak items retry
automatically when connectivity returns (max 3 attempts, then they
wait for a manual retry), Arch/system items only on a manual tap
(admin authorisation/snapshot confirm must never pop up unprompted).
Queued is never reported as installed; cancelling never queues or
drops a queued item.
Settings download policy (shared `customize/*` prefs, enforced
here, live via a config-file watcher): with "Download apps over
metered connections" off, a positively metered connection
(NetworkManager `GENERAL.METERED` via nmcli; `GLASS_STORE_METERED=1/0`
QA override) queues Flatpak/Arch/system installs and updates
instead of downloading, and the queue drains when unmetered —
unknown metered state proceeds and is labelled unknown in
Sources. "Offload unused apps automatically" reconciles a weekly
systemd user timer (`glass-offload-unused.timer`, on Store start
and on pref change) running `flatpak uninstall --unused --user
-y` — unused runtimes only, never apps; off removes the units,
and a missing flatpak/systemctl is reported, not faked. Pure
decision logic in `src/downloadpolicy.h`, harness in
`tests/downloadpolicy_test.cpp` (`-DGLASS_STORE_TESTS=ON`). Builder note: Qt Network joins the link line
(QNetworkInformation; the NetworkManager backend ships with Qt) —
verify qt6-base Network in PKGBUILD depends. Still missing:
ratings/reviews, AUR review.

Permissions editor (Dec 19, 2026, app-depth pass): installed
Flatpak apps now get real toggles in the Permissions sheet --
Network, Home, Host filesystem, All devices, Wayland, X11, Audio,
Session/System bus, SSH agent -- applied with
`flatpak override --user` (grant = positive form, revoke =
negative form, Flatseal grammar; the package is never modified).
Toggle state is the effective state parsed from
`info --show-permissions` (src/permedit.h: `!` removals win, host
implies home), and the sheet reloads after every change so what
shows is what flatpak really did; failures surface verbatim in
the status line and change nothing by guessing. Not-yet-installed
and Arch/AUR sheets stay read-only/honest as before; a running
app must restart to pick up a change, and the sheet says so.
Verified: tests/permedit_test.cpp 34 checks 0 failures
(-DGLASS_STORE_TESTS=ON permedit-test). flatpak is absent in this
sandbox, so the live override round-trip is unexercised here.
Still missing: ratings/reviews (no local source), AUR review.
