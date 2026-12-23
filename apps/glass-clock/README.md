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
action, handles missed alarms (15-min late-fire window, older
recorded missed + "Missed alarm" notification, listed in Clock
until cleared), and ships systemd-user + D-Bus activation units
in daemon/, enabled by default via the shipped systemd user
preset (`90-glass-clock.preset`, `WantedBy=default.target`).
Clock shows real daemon
running/not-running status in the Alarms pane; while it runs the
in-window banner stays silent (no double ring).

Alarm RTC/sound (Dec 18, 2026): bundled original tones
(sounds/, synthesised, glass-dawn/chime/pulse) with selection +
volume + preview in the Alarms pane, repeating until
Snooze/Dismiss (5-min cap); settings.json fields preserved on
save (alarmSoundFile was previously dropped). RTC
wake-from-suspend: daemon programs a wake 60 s before the next
alarm via wakealarm write / rtcwake / transient systemd user
timer with WakeSystem=true, no-stomp on foreign wake alarms,
result shown in Clock — but wakealarm is root-owned on a stock
system, so packaging must grant permission (udev rule or
polkit system helper) or it honestly reports "not permitted"
and fires on resume. Logic test: daemon/tests/run-logic-test.sh
(7 scenarios, temp HOME + private bus + fake notification
server/helpers). Timer still app-only. See daemon/README.md.

Polish8 team4 (Dec 18, 2026): world clock rows/map refresh per
minute (was rebuilding delegates every second); Add City popover
gets scrim/Esc/scale-from-anchor; alarm editor is an anchored
overlay popover (was inline, pushing the list) and alarm rows are
click-to-edit with hover; timer sound is a checkmarked popover (was
cycle-on-click), timer h/m/s fields share one ceil decomposition
(no :60), Space starts/stops stopwatch + timer, panes/banner fade
in, minimum window size. Screenshots:
`iso/screenshots/polish8/team4/clock-*-{dark,light}.png`.

Timer sound playback (Dec 19, 2026): the timer's sound choice was
persisted but never played ("playback needs a sound daemon — not
built yet"). It now rings for real, reusing the alarm tone path
(bundled glass-dawn/chime/pulse, same player/volume as alarms):
picking a tone previews it, finishing repeats it until Dismiss /
Cancel / new timer or a 60 s cap, and a missing tone file or player
is reported in the error line instead of failing silently. Stored
values are now canonical tone names; legacy display strings
("Radial (Default)"/"Chime"/"Bell"/"None") map onto the tones so an
existing settings.json keeps its pick. Harness:
tests/run-timer-sound-test.sh (22 checks). Still app-only: closing
Clock stops a running timer (no timer daemon yet), and there is no
separate timer volume — the alarm volume applies. Bedtime/Sleep and
stopwatch/timer in menu bar remain missing.

Sleep Schedule (Dec 19, 2026): the Alarms pane gains a Sleep
Schedule card — Bedtime + Wake Up (HH:mm, live-committed once both
fields are complete), wake-day chips (Mon–Sun; days are wake-up
days, so a 23:00 bedtime for Monday starts Sunday night), in-bed
duration and next bedtime/wake summary ("8 hr in bed · Bedtime
23:00 Sun · Wake Up 07:00 Mon", "In sleep window now" inside the
window). The wake side is a managed alarm record (id/kind
"sleep-wake", label "Wake Up") in alarms.json, so glass-alarmd
rings it in the background with snooze/missed/RTC-wake unchanged —
no second firing path. Toggling/editing/deleting that row drives
the schedule (Repeat: Never refused); load-time reconciliation
adopts a row toggled/edited while Clock was closed and re-arms a
deleted row. Schedules outside 1–16 h in bed are refused with the
reason shown. Settings persist as sleepEnabled/sleepBedtime/
sleepWakeTime/sleepDays. Harness: tests/run-sleep-schedule-test.sh
(44 checks: midnight-crossing math, weekday/weekend edges,
backend sync/persistence/reconciliation). Still missing: a
bedtime reminder notification (only the wake alarm rings),
per-day different schedules, and Sleep Focus integration.

Bedtime reminder (Dec 19, 2026): glass-alarmd notifies once,
30 minutes before bedtime ("Bedtime soon · Bedtime is 23:00.
Wake Up 07:00."), normal urgency, expires at bedtime, no sound
and no RTC wake (waking the machine to say go to bed is
backwards). Toggle in the Sleep Schedule card (sleepReminder in
settings.json, default on); the daemon's fired-key ledger makes
it once per night across restarts, and a daemon asleep through
the window stays silent instead of nagging after bedtime.
Harness: sleep-schedule suite now 57 checks (reminder window
edges, non-schedule nights, off states, persistence + daemon
loader). Still missing: per-day different schedules, Sleep Focus
integration, stopwatch/timer in menu bar.

Timer Recents (Dec 19, 2026, app-depth chunk): starting a timer
(button or Space, one shared start path) records duration + label
in settings.json `timerRecents` (src/timerrecents.* owns the rules:
newest first, same duration+label dedupes case-insensitively, same
duration with a different label is its own recent, capped at 6,
stored junk sanitised on load, labels single-line/capped). The
Timers pane shows a Recents chip row only when recents exist —
nothing seeded; a pre-recents install's last duration migrates in
as the first unlabelled recent. Tap a chip to restart that exact
timer, × or Delete removes one, Clear removes all; chips are
keyboard-focusable with accessible names and inert while a timer
runs. Harness: tests/run-timer-recents-test.sh (17 checks). Still
missing: per-day sleep schedules, Sleep Focus integration,
stopwatch/timer in menu bar, background timer daemon.

Stopwatch persistence (Dec 19, 2026, app-depth pass): the
stopwatch was session-only QML state — closing Clock lost a
running stopwatch and its laps. State now persists in
settings.json `stopwatch` (src/stopwatchstate.* owns the rules):
a running stopwatch is anchored to wall-clock epoch ms and keeps
counting while Clock is closed, paused elapsed/laps restore
exactly, Reset clears the stored state, junk laps (beyond elapsed,
non-positive, out of order) are dropped and renumbered, a clock
moved backwards re-anchors at the stored elapsed instead of
inventing time, and a run over 30 days freezes paused at the cap.
Button, Space and Lap/Reset share one save path. Harness:
tests/run-stopwatch-state-test.sh (8 checks); backend compile
clean, qmllint parses (GlassUI/GlassClock import warnings only,
no import path in this checkout). Still missing: per-day sleep
schedules, Sleep Focus integration, stopwatch/timer in menu bar,
background timer daemon (timer persistence below).

Timer persistence (Dec 19, 2026, app-depth pass): the timer was
the last session-only state — closing Clock lost a running or
paused countdown, and the pane said so. State now persists in
settings.json `timer` (src/timerstate.* owns the rules): a
running timer is anchored to its wall-clock end and keeps
counting while Clock is closed, paused remaining/label restore
exactly, and a timer that expired while closed comes back
finished — banner on relaunch, rung only if it ended within the
last minute, never hours late. Remaining can never exceed the
total (a backwards clock re-anchors), totals clamp to a week,
labels trim/cap, finished is terminal until Cancel/Start/New.
Start, Pause, Cancel, finish, preset, field edit and New timer
share one save path; the pane copy now states the real
behaviour. Harness: tests/run-timer-state-test.sh (12 checks).
Still missing: per-day sleep schedules, Sleep Focus
integration, stopwatch/timer in menu bar, background timer
ringing (no daemon fires a timer while Clock is closed).

Background timer ringing (Dec 19, 2026, app-depth chunk): the
"background timer ringing (no daemon fires a timer while Clock is
closed)" gap is closed. glass-alarmd now reads the persisted
countdown from settings.json (shared loader in src/alarmstore.h,
validated: running, sane total, positive end) and rings it at
endAtMs even while Clock is closed — Dismiss-only notification
plus the timer tone for up to 60 s at alarm volume, same missed
rules as alarms (≤15 min late rings, older logged and reported
by Clock on relaunch, first-run >2 min baselined), once only via
the fired ledger, and a running timer arms the RTC wake like an
alarm. While the daemon runs the in-app ring stays silent (no
double ring) and the Timer pane copy states which behaviour is
live; without the daemon the old honest copy applies. Verified:
daemon logic test ALL PASS incl. new scenario 8 (background fire
+ dismiss-only notification, no refire across restart, stale and
paused timers silent), timer-state harness 12/12, qmllint parses
(missing-module warnings only). Still missing: per-day sleep
schedules, Sleep Focus integration, stopwatch/timer in menu bar.

Sleep Focus (Dec 19, 2026, app-depth chunk): the Sleep
Schedule card gains a Sleep Focus toggle (sleepFocus in
settings.json, default off — turning Focus on is the user's
call). When on, glass-alarmd drives the shared Focus store
the shell already honours (GlassOS/glass-ui.conf
focus/activeMode): "sleep" at bedtime, cleared at Wake Up,
per-day schedules included, transitions arming the daemon
timer so they land on the minute. Manual Focus always wins:
another mode on at bedtime suppresses Sleep for that night,
turning Sleep off by hand mid-window is not fought, a fresh
manual Focus-off delays enabling until the shell's override
expires, and a Sleep Focus turned on by hand is never
cleared or adopted — ownership/suppression markers in the
same store survive daemon restarts. Rules are the pure
sleepFocusDecision in src/alarmstore.h; harness:
tests/run-sleep-schedule-test.sh extended (decision matrix
incl. per-day-off night, toggle persistence + daemon
loader). Also: per-day sleep schedules (landed just before
this chunk) and drawn x/dot badges replace the last unicode
chip glyphs (timer Recents remove, per-day custom/off).
Still missing: stopwatch/timer in menu bar.
Polish pass (Dec 19, 2026, team 2): world-clock local/city times
share one right edge, timer hr/min/sec labels centred over their
digit fields, disabled alarms/chips/Lap/Cancel desaturate instead of
blanket opacity, sound popup buttons are capsules with chevrons,
recent-timer remove is a drawn glyph, empty alarms use the shared
EmptyState. Still missing: see above.


Menu-bar presence, app side (Dec 19, 2026, app-depth chunk):
the stopwatch/timer now publish to the shared store the shell
already watches live (~/.config/GlassOS/glass-ui.conf, the
Sleep Focus store): clock/menuBar* keys carry visibility,
kind (timer wins over stopwatch, finished stays until
dismissed), text/label/accessible text at publish time, and
the anchor (timer end / stopwatch start epoch ms) a reader
ticks from locally — no per-second store churn, and anchors
stay truthful while Clock and the daemon are both dead (a
timer past its end reads finished). Clock publishes on launch
and every persist; glass-alarmd republishes from settings.json
on every evaluate, so a timer finishing while Clock is closed
flips the published state to finished with no app running.
publish() suppresses no-change writes, so the daemon's 30 s
tick never rewrites the store. Rules + reader-side textAt()
recompute live in src/menubarstate.*; harness:
tests/run-menubar-state-test.sh (21 checks).
Shell reader (Dec 19, 2026, app-depth chunk): MenuBar.qml now
renders clock/menuBar* beside the clock — hourglass/clock glyph,
ticking text recomputed from the anchor every second while
running (a timer past its end reads finished in accent even
with Clock and the daemon dead), timer label when set, click
opens Clock, accessible name from the published spoken form.
The shared-store watcher re-reads on publish; no per-second
store writes. Still missing: live compositor proof of the item
in the bar (dark/light, bright wallpaper) on the VM.

Menu-bar lap state (Dec 19, 2026, app-depth chunk): the
published clock/menuBar* keys now also carry stopwatch lap
state — clock/menuBarLapCount, clock/menuBarLastLapMs and
clock/menuBarLapsTotalMs (elapsed at the newest lap), zeroed
for timer/hidden so no stale lap survives a kind switch.
Laps are validated with stopwatchstate's consistency rules
(junk laps never publish), the accessible text gains
"2 laps, last lap …", a lap press while running is a
semantic change that republishes (plain ticks still do not
churn the store), and MenuBarState::currentLapMsAt() is the
reader-side current-lap recompute from the anchor. Both
publishers (Clock and glass-alarmd) get this for free —
they already pass the stopwatch map. Harness:
tests/run-menubar-state-test.sh 29/29.

Shell lap reader (Dec 19, 2026, app-depth chunk): MenuBar.qml
now renders the lap keys beside the stopwatch item — muted
caption text "2 laps · last 0:35 · 0:12" (lap count, newest
completed lap, current lap ticking locally from the anchor
on the existing 1 s tick, frozen while paused; no per-second
store writes). Hidden for a timer and for a stopwatch with
no laps; stale lap keys from a previous stopwatch are zeroed
on a kind switch and junk values (last lap past the laps
total, total past elapsed) hide the text instead of rendering
nonsense. The accessible name carries the laps via the
published spoken form ("2 laps, last lap …", stable between
publishes so it does not chatter every second; an older
publish without a spoken form gets count + last lap composed
in the shell). The bar stays transparent — no pill or
background behind the lap text. Harness:
tests/run-menubar-state-test.sh 32/32 (reader-side current-lap
defences); qmllint on MenuBar.qml clean apart from the
pre-existing GlassShell/GlassUI import warnings. Still
missing: live compositor proof of the menu-bar item with
laps (dark/light, bright wallpaper) on the VM.

World-clock DST depth (Dec 19, 2026, app-depth chunk):
zone rows now carry the abbreviation in force (EST vs EDT),
daylight-saving state, and the next clock change from the
real tz database ("Clocks go forward 1h · Sun 8 Mar", year
named when it differs, half-hour steps like Lord Howe
stated as 30m); fixed-offset zones (Asia/Kolkata, UTC)
honestly report no next change. Row rules moved out of the
backend into pure src/worldclock.* (fixed-instant testable);
the local-city row shows the same abbrev/next-change via
Clock.localZoneDetails(), and city sublines append abbrev +
next change. Harness: tests/run-worldclock-test.sh (8
checks: NY winter/summer/year-rollover, Kolkata, UTC, Lord
Howe, Auckland day rollover); backend syntax-compiles,
qmllint parses (missing-module warnings only). Still
missing: live compositor proof of the menu-bar item on the
VM.

Meeting Time (Dec 19, 2026, app-depth chunk): the World
Clock pane gains a Meeting Time card — type a date
(YYYY-MM-DD) and wall time (HH:mm, defaults today/now), pick
the source city (local "(you)" or any saved city, chips), and
every saved city states that instant with its date, day shift
(same/next/previous day), abbreviation and GMT offset; the
source row is marked. Conversion rules are pure in
src/worldclock.* (WorldClock::meetingTimes, fixed-instant
testable); the backend (Clock.meetingTimes) only accepts the
local or a saved city as source and strict date/time shapes.
A wall time inside a spring-forward gap is refused naming
the city and date, never silently shifted; a fall-back
overlap converts the first occurrence and notes that it
occurs twice. With no saved cities the card honestly says to
add one first. Nothing is persisted or seeded. Harness:
tests/run-worldclock-test.sh 15 checks (prior 8 plus meeting
conversion Kolkata/New York/Auckland incl. next/previous-day
shifts, EDT/BST summer, DST gap refusal, overlap first
occurrence, dedupe/invalid-zone and impossible-date
refusals); backend syntax-compiles, qmllint parses
(missing-module warnings only). Still missing: live
compositor proof of the menu-bar item on the VM; meeting
times are stated, not saved as alarms/calendar events.

Clock redesign (Dec 23, 2026, Pratik: Alarm not Mac-like, Timer/
Stopwatch unnecessary things): all four tabs cut to Mac grammar —
World Clock map + clean city rows (day · difference, hover remove,
empty state; Meeting Time card removed from UI, backend kept);
Alarms = Sleep Schedule card (bedtime/wake/days/toggle) + "Other"
list (row click edits, toggle only; per-day editor, reminder/Focus
rows, sound/volume/wake footer, next-alarm line removed; Sound
moved into the edit sheet, repeat is day chips only); Stopwatch =
big digits, plain laps, Lap/Reset + Start/Stop (header, fastest/
slowest, empty text removed); Timers = hr/min/sec + Cancel/
Start-Pause, ring while running (presets, Recents, label, sound
picker, explainer removed). Alarm firing fixed: in-app due alarm
now actually rings the alarm tone (was a silent banner), the 1 s
alarm check runs even minimised/inactive, and two alarms in the
same minute both fire (GlassAlarm::dueAlarmIds, harness
tests/run-alarm-due-test.sh). Stopwatch/timer measure on a
monotonic clock in-session (Clock.monotonicMs, QElapsedTimer);
wall anchors still persist for relaunch; centiseconds tick 33 ms.
