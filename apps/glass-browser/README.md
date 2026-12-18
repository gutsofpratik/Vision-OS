# glass-browser — Browser

Status: **written 2026-12-18 (chunk C); compile + offscreen screenshot verified in the chunk-C report. NOT in the ISO yet** — parent wires `profile/packages.x86_64` and the `glass-apps` metapackage after review; Arch/VM session test still pending.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Scope: bookmarks/history + external open (engine stub).

Real local data only (JSON in the app data folder); nothing seeded or faked. Honest stubs are labelled in the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-browser/PKGBUILD`).
