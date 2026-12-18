# Vision OS icon repo hunt (Dec 18, 2026)

Pratik order: find a GitHub repo already having icons rather than creating our own.
Method: GitHub API metadata (stars/pushed/license SPDX) verified Dec 18, 2026;
license files read in cloned repos for Colloid/Tela/Qogir/Reversal (all GPL-3.0
`LICENSE`/`COPYING` in tree) and raw-fetched for Papirus (GPL-3.0), Adwaita
(LGPL-3.0 OR CC-BY-SA-3.0-US), La Capitaine (GPL-3.0+), Breeze (LGPL-2.1).
Shallow-cloned Colloid, Tela, Qogir, Reversal; coverage checked by resolving
`src/` + `links/` aliases for our 20 shipped apps + Downloads + Trash (=22).
Comparison sheet (same 10 apps, actual icons): `screenshots/icon-repo-compare.png`.

## Recommendation: Tela (vinceliuice/Tela-icon-theme)

- https://github.com/vinceliuice/Tela-icon-theme — GPL-3.0, 1,916 stars,
  pushed 2026-08-10, maintained.
- Coverage 21/22 by name resolution (only Disks needs an alias we add:
  `org.glassos.Disks` → Tela `gnome-disks`/`drive-harddisk` equivalent);
  full theme also covers folders, file types (mimetypes), devices, actions,
  status/symbolic glyphs — thousands of icons, so third-party apps in the
  Dock/launcher also get real icons instead of letter tiles.
- Style (see sheet): flat, colorful, consistent rounded-square silhouettes,
  restrained detail — closest to premium/minimal of the non-Apple-clone sets,
  readable at Dock size. Not a macOS recreation.
- Runner-up Colloid (1,239 stars, GPL-3.0, 22/22) is softer/rounder but its
  Store icon is an App-Store-style "A" — Apple-lookalike risk; if Pratik
  prefers Colloid, swap Store/Calendar glyphs for Tela equivalents.

## Table (verified Dec 18, 2026)

| Theme | Repo | License | Stars | Pushed | Coverage/notes | Apple-clone risk |
|---|---|---|---|---|---|---|
| **Tela** | vinceliuice/Tela-icon-theme | GPL-3.0 | 1,916 | 2026-08-10 | 21/22 cloned-checked; folders/mime/devices/actions/status full | Low |
| Colloid | vinceliuice/Colloid-icon-theme | GPL-3.0 | 1,239 | 2026-08-29 | 22/22 cloned-checked; full categories | Medium — Store "A", Calendar red-date mac-like |
| Qogir | vinceliuice/Qogir-icon-theme | GPL-3.0 | 952 | 2025-11-04 | 22/22 cloned-checked; squarer, older feel | Low |
| Reversal | yeyushengfan258/Reversal-icon-theme | GPL-3.0 | 738 | 2026-03-17 | 22/22 cloned-checked; rectangle variant of Colloid family | Medium — Camera/Calendar mac-like |
| Papirus | PapirusDevelopmentTeam/papirus-icon-theme | GPL-3.0 | 8,276 | 2026-12-13 | Largest coverage in Linux; in Arch repos (`papirus-icon-theme`); flat, a bit cartoon/office-y for Glass | Low |
| Fluent | vinceliuice/Fluent-icon-theme | GPL-3.0 | 906 | 2026-08-30 | Windows Fluent style — wrong direction (macOS-first law) | Microsoft-lookalike, avoid |
| WhiteSur | vinceliuice/WhiteSur-icon-theme | GPL-3.0 | 2,149 | 2026-09-10 | "MacOS Big Sur style" per repo description | **High — recreates macOS icons; do not ship** |
| McMojave-circle | vinceliuice/McMojave-circle | GPL-3.0 | 454 | 2025-12-08 | macOS Mojave circle recreation | **High — do not ship** |
| Vimix | vinceliuice/Vimix-icon-theme | NOASSERTION (unverified) | 445 | 2025-10-17 | Material-ish; license not machine-verified | Low, but license gap |
| Zafiro | zayronxio/Zafiro-icons | GPL-3.0 | 466 | 2024-11-05 | Flat light; stale ~2 years | Low |
| elementary | elementary/icons | GPL-3.0 | 606 | 2026-12-11 | Beautiful but sparse app coverage, elementary-specific names | Low |
| Breeze | KDE/breeze-icons | LGPL-2.1 | 284 (mirror) | 2026-12-15 | KDE default; outline-heavy, Plasma feel, already in ISO deps | Low |
| Adwaita | GNOME/adwaita-icon-theme | LGPL-3.0 OR CC-BY-SA-3.0 | 202 (mirror) | 2026-12-01 | GNOME default; symbolic-first, few colorful app icons | Low |
| Flat Remix | daniruiz/flat-remix | GPL-3.0 | 1,771 | 2026-11-16 | Material-inspired, colorful; credible alternative | Low |
| La Capitaine | keeferrourke/la-capitaine-icon-theme | GPL-3.0+ | 1,997 | 2021-11-25 | macOS+Material inspired; unmaintained 5 years | Medium-high, stale |
| Numix Circle | numixproject/numix-icon-theme-circle | GPL-3.0 | 938 | 2026-02-21 | Circle masks fight Dock squircle language | Low |
| Yaru | ubuntu/yaru | GPL-3.0 | 1,574 | 2026-12-18 | Ubuntu identity, orange/purple | Low, wrong identity |
| Mint-Y | linuxmint/mint-y-icons | unverified (no LICENSE at root) | 171 | 2026-12-06 | Mint identity | Low, license gap |

## GPL obligations (all top candidates are GPL-3.0)

Shipping Tela/Colloid/etc. in the ISO is fine, including commercially, if we:
1. Include the GPL-3.0 license text + copyright/attribution in the package.
2. Provide corresponding source for the icons as shipped (the upstream repo
   link + any modifications we make, published — e.g. our alias additions and
   any recolored variants must be available under GPL-3.0).
3. Don't add restrictions; users may copy/modify/redistribute the icons.
GPL on icons does **not** force Vision OS shell/apps code to be GPL — icons are
separate works aggregated in the ISO, not linked into our binaries. Keep them
in their own package (`glass-icon-theme` wrapping upstream) to keep that clean.
Apple/Microsoft clone risk is separate from GPL: WhiteSur/McMojave/Fluent
recreate another company's icon designs; GPL from the theme author cannot
grant Apple's/Microsoft's design rights — excluded above.

## Integration plan (main builder)

1. Package Tela as `glass-icon-theme` (or install upstream via its
   `install.sh` into the airootfs): `/usr/share/icons/Tela/` + `Tela-dark`,
   ship LICENSE + source URL in package, note modifications.
2. Map our 20 apps: add `Icon=` names in each `org.glassos.*.desktop` pointing
   at Tela names (system-file-manager, systemsettings, softwarecenter,
   gwenview, terminal, accessories-calculator, calendar, elisa, cheese,
   accessories-text-editor, gnome-clocks, weather, ark,
   utilities-system-monitor, spectacle, kate, gnome-disks, crow-translate,
   org.gnome.Todo, help-about) or add `org.glassos.*.svg` symlinks in the
   theme's apps/scalable — symlinks are cleaner, one alias file per app.
3. Downloads = `folder-download`, Trash = `user-trash` (places), folders =
   `folder` family, file types from Tela mimetypes — delete letter-tile
   fallback paths in Dock/launcher once theme is default.
4. Set default icon theme in shell/Settings appearance (dark/light variant
   follows appearance), keep Clear/Tinted as future Glass-original work.
5. Verify: Dock/launcher/Files/Settings screenshots dark+light, 16px
   sidebar legibility, missing-icon audit script over all .desktop files.
6. If Pratik picks Colloid instead: same plan, swap Store + Calendar icons
   to non-Apple-lookalike glyphs before shipping.
