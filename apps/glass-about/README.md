# glass-about — About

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
via `glass-ui`, original icon. Scope: real system information — QSysInfo, kernel, CPU model from /proc/cpuinfo, RAM from /proc/meminfo, Vision OS version — with a Copy button for support reports.

Real data only; nothing seeded or faked. Honest stubs are labelled in
the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-about/PKGBUILD`).

Update 2026-12-18 (Apps A4): premium hero (drawn glass orb, version
pill, device name), processor/memory/storage spec chips, memory +
storage usage bars, grouped sections (Overview / Processor &
Graphics / Memory & Storage / Display & Power / Software) with real
GPU (DRM sysfs PCI ids, vendor named, model never guessed), cores,
uptime, storage volumes + filesystem, displays, battery, session.
Reads /etc/os-release: on Vision OS it shows the Glass version; on a
dev host it names the host OS honestly. Copy report = timestamped
plain-text version of the same facts; no serials/MAC/IP collected.
Compile + qmllint clean; screenshots/apps-a-about.png verified.

Polish (2026-12-18, apps8 team5): tree expand/collapse animation
with rotating chevron, selection crossfade, animated usage bars.
Fixes: toolbar/breadcrumb canvases now repaint on glyph/state/theme
change (copy→check never redrew), usage detail text no longer
clipped at the right edge. Compile + qmllint 0; screenshots
`apps8/team5/about-{dark,light}.png`.
Team 3 audit (2026-12-18): signed-in user falls back to passwd when
USER/LOGNAME are unset (was blank/(unknown)); GPU scan matches
card10+; Copy report only shows the check when the clipboard write
actually happened; minimum window 860x560.

Save report (Dec 19, 2026, app-depth pass): File > Save Report…,
the toolbar save glyph, or Ctrl+S writes the same timestamped
report Copy uses to Documents as "Vision OS System Report.txt"
(next saves take "… 2.txt", … — an existing report is never
overwritten, and a failed write removes its partial file). The
toolbar status names the real path written, or the real error.
Verified: tests/run-save-test.sh 6/6 PASS (plain name, same body
as Copy, second save suffixed, first untouched).

os-release parsing (backend batch543): value quoting follows
os-release(5) — single-quoted values (ID='glassos') and backslash
escapes inside double quotes parse correctly instead of missing
the Vision OS identity / showing literal backslashes
(src/osrelease.h, tests/run-osrelease-test.sh 16 checks).
