# glass-podcasts — Podcasts

Status: **written 2026-12-18 (native apps batch B, 27->57 parity);
compile verified against `build/prefix` (glass-ui prebuilt);
qmllint(0)+offscreen-smoke(3s, clean log) verified against a locally
built glass-ui in `build/prefix-batchb` (the shared prefix's qmltypes
are from a newer Qt and trip local qmllint 6.4 with import warnings
unrelated to this app); NOT yet wired into
`profile/packages.x86_64` or the `glass-apps` metapackage — parent
wires shared files. ISO not rebuilt in this batch; Arch/VM session
test still pending.**

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Scope: subscribe to a podcast RSS feed by URL; the feed is fetched and parsed (QXmlStreamReader) and its episodes listed. In-app playback is not built yet — episodes open via their enclosure/page link in the browser.

Real data only; nothing seeded or faked. Honest stubs are labelled in
the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-podcasts/PKGBUILD`).
