# glass-dictionary — Dictionary

Status: **written 2026-12-18 (round-4 batch, apps 20–27 of 57); compile+qmllint(0)+offscreen-smoke verified in the Arch chroot (check-compile.sh logic, targeted at this batch; full-script run still owed); wired into `profile/packages.x86_64` and the `glass-apps` metapackage. ISO not rebuilt in this batch; Arch/VM session test still pending.**

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Scope: prefix lookup in the system wordlist when one is installed, plus user-added words with definitions.

Real local data only; nothing seeded or faked. Honest stubs are labelled in the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-dictionary/PKGBUILD`).
