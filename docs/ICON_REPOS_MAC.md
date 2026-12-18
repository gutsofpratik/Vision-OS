# Vision OS mac-related icon repo hunt 2 (Dec 18, 2026)

Pratik rejected Tela/Colloid/Qogir/Reversal: "not that premium find something
related to mac". This hunt covers mac-related themes only.
Comparison sheet: `screenshots/icon-mac-compare.png` (official repo preview
images, enlarged — MacTahoe / WhiteSur / McMojave-circle / La Capitaine).

Method/honesty note: GitHub API + repo pages verified Dec 18, 2026 (stars,
license SPDX, pushed dates, README wording, root files incl. `COPYING`).
MacTahoe was shallow-cloned and its `COPYING` is GPL-3.0 in-tree; a sandbox
execution-risk check then flagged processing cloned content, so no cloned
SVGs were rendered/executed and clone-based 22-icon coverage was NOT
re-verified here. Coverage below is preview-visible + repo structure
(`src/` + `links/` full freedesktop categories), to be clone-verified by the
integrator before shipping. No integration done.

## Recommendation (premium mac feel): MacTahoe — with a hard risk note

- **vinceliuice/MacTahoe-icon-theme** — https://github.com/vinceliuice/MacTahoe-icon-theme
  GPL-3.0 (`COPYING` in tree), 581 stars, pushed 2026-09-10, created
  2025-06-27, maintained (86 commits, 4 releases). README: "MacOS Tahoe like
  icon theme for linux desktops". Color variants, bold panel icons, cursors.
- Why premium: it is the only candidate with the current Tahoe look —
  glassy squircle, soft specular, calm palette, consistent optical size.
  Preview alone shows our core set covered in-style: Files, Calendar,
  Calculator, Store, Weather, Photos, Music, Terminal, Settings, Notes,
  folders incl. Downloads, Trash (empty+full). Full `src/`+`links/` theme
  structure implies folders/mimetypes/devices/actions/status like the rest
  of the vinceliuice family; exact 22/22 alias check still owed.
- **RISK — recreates Apple designs, not merely mac-inspired.** Preview
  glyphs are recognisably Apple's: Finder two-tone face, Safari compass,
  Photos pinwheel flower, App Store "A", Maps, Music note on red,
  Settings gear, Calendar Tue/1. GPL-3.0 from the theme author licenses
  *his* artwork; it cannot grant Apple's design/trademark rights.
  Shipping MacTahoe as-is repeats the WhiteSur problem from hunt 1 and
  breaks Vision OS's standing IP line (no identical/redrawn Apple icons).
- Usable paths, Pratik's call:
  1. **MacTahoe material, swapped glyphs (recommended):** adopt the Tahoe
     squircle/glass material + generic icons, replace the Apple-identical
     glyphs (Finder face, Safari, Photos flower, App Store A, Maps,
     Music, Settings gear, Calendar) with original Glass glyphs in the
     same material. Most premium, defensible.
  2. WhiteSur with `-a` alternative ("redesigned MacOS default icons")
     + `original/` set — check how far the redesigns actually move.
  3. Ship MacTahoe untouched — NOT recommended; named here only so the
     choice is explicit, not accidental.

## Table (verified Dec 18, 2026)

| Theme | Repo | License | Stars | Pushed | Coverage/style | Apple-clone risk |
|---|---|---|---|---|---|---|
| **MacTahoe** | vinceliuice/MacTahoe-icon-theme | GPL-3.0, COPYING in tree | 581 | 2026-09-10 | Tahoe glass squircle; preview covers core 10 + folders/Downloads/Trash; full src+links categories, 22/22 alias check owed | **High — recreates Apple glyphs (Finder/Safari/Photos/App Store/Maps/Music)** |
| WhiteSur | vinceliuice/WhiteSur-icon-theme | GPL-3.0, COPYING at root | 2,149 | 2026-09-10 | "MacOS Big Sur like"; biggest mac-theme coverage, 962 commits, alternative redesigned set (`-a`, `original/`) | **High as-is** (Finder face in preview); alternative set lowers it, unverified how far |
| McMojave-circle | vinceliuice/McMojave-circle | GPL-3.0, COPYING at root | 454 | 2025-12-08 (hunt 1) | "MacOSX Mojave like circle", based on OSX_ONE; circles fight Dock squircle, dated | High — Finder face, Photos flower, App Store A, Safari in preview |
| La Capitaine | keeferrourke/la-capitaine-icon-theme | Dual MIT + GPLv3 per README (artwork GPLv3; GitHub SPDX NOASSERTION), LICENSE+COPYING at root | 1,997 | 2021-11-25 | macOS+Material "inspiration", gradients/shadowing; mixed shapes, pre-Big Sur feel | Medium-high — Finder-like face, Safari compass; stale 5 years is the bigger problem |
| BigSur | yeyushengfan258/BigSur-icon-theme | GPL-3.0, COPYING at root | 106 | 2025-11-14 | Colorful Big Sur-ish, `-a` alternative redesigned macOS icons; small community | High as-is, same alternative-set caveat |
| Cupertino-iCons | USBA/Cupertino-iCons | **No license file at root** | 76 | old (31 commits, created 2018) | "macOS like" for GNOME/elementary/Deepin; Sonoma variants circulate via OpenDesktop, not this repo | High + license gap — do not ship |
| Monterey / Sequoia / OSX-Arc | — | — | — | — | No maintained standalone GitHub icon theme found under these names; Monterey/Sequoia looks in the wild are WhiteSur + Cupertino-iCons combos, OSX-Arc is a GTK theme, not icons | n/a |

## GPL obligations (same as hunt 1)

GPL-3.0 themes can ship in the ISO incl. commercially: include license +
attribution, publish source of icons as shipped (upstream + our
aliases/swapped glyphs under GPL-3.0), no added restrictions. Icons in
their own package = aggregation, does not force shell/app code GPL.
Apple-design risk is separate from GPL and is the deciding factor above.

## Next step (integrator, after Pratik verdict)

1. If MacTahoe-material path: clone-verify 22/22 aliases
   (20 apps + Downloads + Trash), list every Apple-identical glyph,
   swap those, screenshot Dock/launcher dark+light enlarged.
2. If WhiteSur-alternative path: render `-a`/`original/` set for the
   same 10 apps first and judge distance from Apple glyphs before commit.
3. Either way: `glass-icon-theme` package, LICENSE + source URL shipped,
   missing-icon audit over all `.desktop` files before any done claim.

## Integration (Dec 18, 2026, Pratik locked + confirmed — do not re-ask)

MacTahoe integrated as `glass-icon-theme` package
(`packaging/glass-icon-theme/`, upstream pinned commit
839848b9a8a38a92a6936e30c4abe35cc6f2546d in
`assets/icon-theme-src/upstream/`). Upstream install.sh never
executed; data-only copy + MacTahoe-light/-dark inheriting variants
+ `org.glassos.*` aliases (`assets/icon-theme-src/aliases.tsv`,
22 = 20 apps + Downloads + Trash, generic alternatives for
Apple-trademark glyphs, no redraw). Default `MacTahoe-dark` via
kdeglobals/GTK settings; shell resolver + Dock stacks point at the
theme. Verified: `scripts/check-icon-theme.sh` ALL OK (aliases,
20 .desktop Icon=, folders/mimetypes, dark trash, 0 broken links);
dock proof `screenshots/dock-mactahoe.png` dark+light. No ISO
rebuild here — main builder rebuilds + VM-verifies.
