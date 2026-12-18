# glass-alarmd — Glass Clock alarm daemon

Background alarm daemon (C++ / QtCore + QtDBus, no GUI). It reads the
**same** `alarms.json` the Clock app writes — shared format and path in
`../src/alarmstore.h` — so there is no second alarm store to drift.

## Shared format

`$XDG_DATA_HOME/GlassOS/glass-clock/` (Qt AppDataLocation for
GlassOS/glass-clock; the daemon spells the path out from
GenericDataLocation because its own AppDataLocation would differ):

- `alarms.json` — array of `{id, time "HH:mm", label, enabled, days,
  armedAt?}`; `days`: `""` every day, `"never"` one-time, else CSV of
  1=Mon..7=Sun. `armedAt` (ISO, optional, added 2026-12-18) is stamped
  by the app on add/edit/enable. Unknown fields are preserved on rewrite.
- `settings.json` — app settings; optional `alarmSoundFile` is honoured.
- `snooze.json` — `{alarmId, label, fireAt}`; written by the app's Snooze
  button and by the daemon's notification Snooze action (9 minutes).
- `alarmd-state.json` — daemon bookkeeping `{lastRun, fired[], missed[]}`.

Overrides for tests/debugging: `GLASS_CLOCK_DATA_DIR`,
`GLASS_ALARMS_FILE`, `GLASS_ALARM_SOUND`,
`GLASS_ALARMD_MISSED_WINDOW_MIN` (default 15).

## Behaviour

- Watches `alarms.json`/`snooze.json`/`settings.json` + the directory
  (atomic saves replace the inode) with `QFileSystemWatcher`, debounced,
  and reschedules. Corrupt JSON keeps the previous schedule and logs —
  it never silently cancels every alarm.
- Repeat days honoured; a one-time (`never`) alarm disables itself in
  `alarms.json` after firing or being recorded missed.
- On fire: `org.freedesktop.Notifications` Notify (urgency critical,
  category `alarm`, never-expire, **Snooze 9 min** / Dismiss actions)
  plus sound (below). Delivery success/failure is logged; with no
  session bus the daemon keeps scheduling and logs the honest failure.
- Missed alarms: an occurrence ≤15 min late (configurable) still fires,
  labelled missed — covers daemon restart and suspend/resume. Older
  occurrences (≤24 h, and only after the daemon last ran or the alarm
  was armed) are recorded in `alarmd-state.json` `missed[]` and do not
  fire. First run ever: only a ≤2-min-old occurrence fires; older ones
  are baselined silently (no ringing for alarms set before the daemon
  existed). An alarm armed after today's occurrence never fires for
  that past occurrence (`armedAt` guard).
- Sound: `settings.json` `alarmSoundFile`, else `$GLASS_ALARM_SOUND`,
  else the freedesktop `alarm-clock-elapsed.oga`/`bell.oga` if
  installed; played via `paplay`/`pw-play`/`ffplay`/`aplay`. No sound
  file or no player = logged no-op, never faked. (Clock's timer-sound
  *name* setting is not a file and is not used here.)
- Owns `org.glassos.AlarmDaemon` on the session bus (single instance;
  `Status()`/`Ping()` methods). The Clock UI checks `ListNames` —
  deliberately not `isServiceRegistered`, which would D-Bus-activate
  the daemon — to show running/not-running. While the daemon runs, the
  app's in-window banner stays silent to avoid a double ring.
- `--check` prints alarms + next occurrences and exits; `--help` too.

## Packaging (wired at ISO go, not yet)

`glass-alarmd.service` (systemd user unit, `Type=dbus`,
`WantedBy=graphical-session.target`) and
`org.glassos.AlarmDaemon.service` (D-Bus activation) live here and are
installed by this directory's CMakeLists (`lib/systemd/user`,
`share/dbus-1/services`). Enabling the unit in the ISO profile /
metapackage is packaging work for Pratik's final ISO go — nothing
outside this app directory was touched.

## Honest gaps

- **No RTC/suspend wake**: the machine must be awake to ring. If it was
  suspended across the alarm, the daemon fires on resume within the
  missed window (timer re-evaluates at least every 30 s); it does not
  program `rtcwake`/systemd timers.
- **Sound depends on a real file + player** on the system; Vision OS
  does not ship an alarm sound yet, so out of the box this is a logged
  no-op until a sound is bundled or `alarmSoundFile` is set.
- Timer/stopwatch are still Clock-app-only (labelled in the UI); the
  daemon handles alarms + snooze only.
- If Clock and the daemon write `alarms.json` in the same instant, the
  last atomic replace wins (both preserve unknown fields; the window
  is tiny and the watcher resyncs).

## Build + test

```sh
cmake -S daemon -B /tmp/alarmd-build -DGLASS_ALARMD_TESTS=ON
cmake --build /tmp/alarmd-build
daemon/tests/run-logic-test.sh /tmp/alarmd-build/glass-alarmd \
    /tmp/alarmd-build/fake-notifications
```

The logic test runs temp-HOME scenarios against a private session bus
with a fake `org.freedesktop.Notifications` server: watcher reschedule,
on-time fire + one-time self-disable, notification Snooze → snooze
fire, missed-recent fires late, missed-old recorded without firing,
and the no-session-bus honest log.
