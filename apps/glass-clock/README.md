# glass-clock — Clock

Status: **written 2026-12-18 (chunk C); compile + offscreen screenshot verified in the chunk-C report. NOT in the ISO yet** — parent wires `profile/packages.x86_64` and the `glass-apps` metapackage after review; Arch/VM session test still pending.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Scope: world clock, alarms, stopwatch, timer.

Real local data only (JSON in the app data folder); nothing seeded or faked. Honest stubs are labelled in the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-clock/PKGBUILD`).

Debugging team 2 (Dec 18, 2026): world-clock search no longer
offers tzdata plumbing (Etc/GMT+5, posix/, Factory, bare
aliases; UTC stays), timer sound choice now really persists
(it claimed "saved" but was session-only), corrupt JSON moved
aside instead of overwritten, atomic saves, "1 alarm(s)" plural.
Still missing (backend-pending, labelled): timer daemon +
timer sound playback, Bedtime/Sleep, stopwatch/timer in menu bar.

Alarm daemon (Dec 18, 2026): `daemon/glass-alarmd` (QtCore/DBus)
reads the same alarms.json (shared format in src/alarmstore.h),
watches it, fires org.freedesktop.Notifications with a Snooze
action + sound when a sound file exists, handles missed alarms
(15-min late-fire window, older recorded missed), and ships
systemd-user + D-Bus activation units in daemon/ for packaging
at ISO go. Clock shows real daemon running/not-running status in
the Alarms pane; while it runs the in-window banner stays silent
(no double ring). Logic test: daemon/tests/run-logic-test.sh
(4 scenarios, temp HOME + private bus + fake notification
server). Honest gaps: no RTC/suspend wake, no bundled alarm
sound yet (logged no-op), timer still app-only. See
daemon/README.md.

Polish8 team4 (Dec 18, 2026): world clock rows/map refresh per
minute (was rebuilding delegates every second); Add City popover
gets scrim/Esc/scale-from-anchor; alarm editor is an anchored
overlay popover (was inline, pushing the list) and alarm rows are
click-to-edit with hover; timer sound is a checkmarked popover (was
cycle-on-click), timer h/m/s fields share one ceil decomposition
(no :60), Space starts/stops stopwatch + timer, panes/banner fade
in, minimum window size. Screenshots:
`iso/screenshots/polish8/team4/clock-*-{dark,light}.png`.
