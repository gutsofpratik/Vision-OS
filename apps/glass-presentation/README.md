# glass-presentation — Presentation

Status: **written 2026-12-18 (native apps batch A, 27→57 parity); compile + qmllint(0) + offscreen-smoke verified locally against build/prefix glass-ui. NOT yet wired into `profile/packages.x86_64` or the `glass-apps` metapackage — parent wires shared files. ISO not rebuilt; Arch/VM session test still pending.**

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon.

Real local data only; nothing seeded or faked. Honest limits are labelled
in the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-presentation/PKGBUILD`).
