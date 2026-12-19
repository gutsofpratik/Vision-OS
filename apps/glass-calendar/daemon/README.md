# glass-calendard — Glass Calendar alert daemon

Background alert daemon (C++ / QtCore + QtDBus, no GUI). It reads
the **same** `events.json` the Calendar app writes — same
`GlassOS/glass-calendar` AppDataLocation, through the app's own
`CalendarBackend` — so recurrence expansion, EXDATEs, overrides and
multi-day spans behave identically in the app and here. There is no
second recurrence engine to drift. The daemon never writes
`events.json`.

## Shared format

`$XDG_DATA_HOME/GlassOS/glass-calendar/`:

- `events.json` — written by Calendar. An event's `alertMinutes`
  is `-1` (no alert) or minutes before the start (0 = at the
  event, up to 40320 = 4 weeks). All-day events anchor at **09:00
  local** on the start day, so "1 day before" fires 09:00 the day
  before, never midnight. The same field round-trips to CalDAV and
  `.ics` as a `VALARM` (`ACTION:DISPLAY`, relative `TRIGGER`).
- `alertd-state.json` — daemon bookkeeping `{fired: {key: iso},
  snoozes: {key: {until, count}}, lastError, lastRun}`. Keys are
  `seriesId|occurrenceDate|offset|start`, so editing an event's
  start or alert re-arms it, while a title edit does not refire.
  Entries older than 90 days are pruned.

Overrides for tests/debugging: `GLASS_CALENDARD_MISSED_MINUTES`
(default 15), `GLASS_CALENDARD_SNOOZE_SECONDS` (default 600).

## Behaviour

- Watches `events.json` + its directory (atomic saves replace the
  inode) with `QFileSystemWatcher`, debounced, and reschedules.
  Also re-checks at least every 60 s, so suspend/resume and clock
  changes are picked up. Occurrences are collected from yesterday
  to +400 days (a yearly series always has its next occurrence in
  window; farther events enter the window as time passes).
- On fire: `org.freedesktop.Notifications` Notify (app "Calendar",
  icon `org.glassos.Calendar`, urgency normal, never-expire,
  **Snooze 10 min** / Dismiss actions) — the same pattern as
  `glass-alarmd`. Body names the start ("Starts in 15 minutes ·
  09:30 · Room 1", "All day tomorrow"). Snooze re-fires once per
  snooze; dismiss needs nothing (already marked fired).
- Overdue alerts: if the event has **not started yet**, the alert
  fires however overdue it is (daemon was off, or the event was
  created inside its alert window). If the event already started,
  it fires only within the 15-minute grace window; older alerts
  are baselined silently in state, so a restart after days off
  never produces a notification storm.
- Cancelled events, completed to-dos, and invitations the user
  declined (`selfPartstat: DECLINED`) do not alert.
- Delivery failure (no session bus, no notification server) is
  logged, retried on the 60 s re-check up to 3 attempts, then
  recorded in `lastError` — never claimed as success. Corrupt
  `alertd-state.json` starts clean and logs (worst case an alert
  inside its grace window fires once more).
- Owns `org.glassos.CalendarDaemon` on the session bus (single
  instance; `Status()` / `Ping()` methods). The Calendar UI checks
  `ListNames` — deliberately not `isServiceRegistered`, which
  would D-Bus-activate the daemon — and labels in the editor
  whether alerts will actually fire.
- `--check` prints the data dir, stored-event count, daemon
  running state, next alerts (with the 09:00 all-day anchor) and
  state counts, then exits. `--help` too.

## Honest limits

- No wake-from-suspend programming (unlike `glass-alarmd`'s RTC
  routes): if the machine is asleep at the alert time, the alert
  fires on resume under the overdue rules above.
- Alerts are wall-clock local time; time-zone support is still
  pending in Calendar itself (TZID wall times kept as-is), and the
  daemon inherits that.
- One alert per event (the modelled VALARM). Extra server alarms
  (audio, absolute/end-related triggers, repeats) ride through
  sync verbatim but do not fire here.
- Without a session bus the daemon still runs and logs delivery
  failures; single-instance cannot be enforced then (state dedupe
  still prevents refires).

## Packaging (for the packaging team — not wired here)

Already installed by this directory's CMakeLists: the daemon
binary, `glass-calendard.service` (systemd user unit, `Type=dbus`,
`WantedBy=graphical-session.target`), the D-Bus activation file,
and this README as `share/doc/glass-calendar/daemon-README.md`.

Still needed from packaging/ISO work:

1. **Enable** `glass-calendard.service` in the user session
   (preset or metapackage `WantedBy`). Until then, D-Bus
   activation only starts it if something calls
   `org.glassos.CalendarDaemon` — Calendar deliberately does not,
   so alerts honestly report "service isn't running" in the UI.
2. A notification server in the session (the shell's own, or any
   `org.freedesktop.Notifications` provider).

## Tests

`../tests/run-alert-test.sh` builds the backend alert harness plus
this daemon and a fake notification server, then runs the daemon
on a private session bus (`dbus-run-session`) against seeded
events: due + recurring alerts fire, snooze refires, restart
dedupes, and no-alert/EXDATE/declined/stale events stay silent.
