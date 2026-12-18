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
- Updates: `remote-ls --updates` list + `flatpak update --user`;
  system/pacman update is labelled, not faked.
- Compatibility Centre / universal installer: file verdict with lane
  badge (Linux/Windows/Android/macOS), score/100, route, lane-tool
  presence and exact blockers; "Install / Run via lane" routes for
  real — Flatpak file install, AppImage launch, Wine per-app prefix
  (`~/.local/share/glass-compat/wine/<app>`, msi via msiexec),
  `waydroid app install` — and refuses score < 40 (kernel anti-cheat,
  banking/Play Integrity) or names the missing lane tool
  (Waydroid/Darling not in ISO yet). Darling stays experimental,
  CLI-mainly; .deb/.rpm verdict-only (Arch base).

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
