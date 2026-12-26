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
- `settings.json` — app settings: `alarmSound` (bundled tone name or
  `"none"`), `alarmSoundFile` (custom file, wins over the bundled
  name), `alarmVolume` 0–100 (default 80), `wakeFromSuspend` (default
  true), and `timer` — the persisted countdown `{running, finished,
  totalSeconds, remainingMs, endAtMs, label}` plus `timerSound`.
  Clock's Alarms/Timer panes edit these; unknown fields are preserved
  by both writers.
- `snooze.json` — `{alarmId, label, fireAt}`; written by the app's Snooze
  button and by the daemon's notification Snooze action (9 minutes).
- `alarmd-state.json` — daemon bookkeeping `{lastRun, fired[],
  missed[], missedDismissed[], rtc{programmed, for, routes, error,
  wakealarmEpoch}}`. Clock reads `missed[]`/`rtc` for its Alarms pane
  and clears missed alarms by tombstoning their keys into
  `missedDismissed[]` (the daemon merges tombstones, never resurrects).

Overrides for tests/debugging: `GLASS_CLOCK_DATA_DIR`,
`GLASS_ALARMS_FILE`, `GLASS_ALARM_SOUND`, `GLASS_ALARM_SOUND_DIR`
(honoured only under `GLASS_CLOCK_TEST_HARNESS=1` with a canonical
temp path — security batch521; production ignores them),
`GLASS_ALARMD_MISSED_WINDOW_MIN` (default 15),
`GLASS_ALARMD_RING_SECONDS` (default 300), `GLASS_ALARMD_RTC=off`,
`GLASS_ALARMD_WAKEALARM` (wakealarm path; temp regular file under
`GLASS_CLOCK_TEST_HARNESS=1` only, else the real RTC node — batch496),
`GLASS_ALARMD_SYSTEMD_RUN` / `GLASS_ALARMD_SYSTEMCTL` /
`GLASS_ALARMD_RTCWAKE` (helper path, or `off` to disable a route;
players/helpers are trusted-system-dir only, never PATH-resolved —
an override is honoured only for a trusted-dir binary, or a temp
fake under `GLASS_CLOCK_TEST_HARNESS=1`).

## Behaviour

- Watches `alarms.json`/`snooze.json`/`settings.json` + the directory
  (atomic saves replace the inode) with `QFileSystemWatcher`, debounced,
  and reschedules. Corrupt JSON keeps the previous schedule and logs —
  it never silently cancels every alarm.
- Repeat days honoured; a one-time (`never`) alarm disables itself in
  `alarms.json` after firing or being recorded missed.
- On fire: `org.freedesktop.Notifications` Notify (urgency critical,
  category `alarm`, never-expire, **Snooze 9 min** / Dismiss actions)
  plus ringing sound (below); both actions stop the ring at once.
  Delivery success/failure is logged; with no session bus the daemon
  keeps scheduling and logs the honest failure.
- Missed alarms: an occurrence ≤15 min late (configurable) still fires,
  labelled missed — covers daemon restart and suspend/resume. Older
  occurrences (≤24 h, and only after the daemon last ran or the alarm
  was armed) are recorded in `alarmd-state.json` `missed[]`, do not
  ring, and raise a one-time dismiss-only **"Missed alarm"**
  notification; Clock lists them until cleared. An expired snooze is
  recorded the same way. First run ever: only a ≤2-min-old occurrence
  fires; older ones are baselined silently (no ringing or missed
  notification for alarms set before the daemon existed). An alarm
  armed after today's occurrence never fires for that past occurrence
  (`armedAt` guard).
- Sound: bundled **original** tones in `../sounds/` (glass-dawn default,
  glass-chime, glass-pulse — synthesised by
  `sounds/generate_alarm_sounds.py`, no samples/Apple sounds), installed
  to `share/glass-clock/sounds` by this directory's CMakeLists and
  resolved from there (or `$GLASS_ALARM_SOUND_DIR`, exe-relative
  `../share/...`, user data dir, `/usr/share/...`). Precedence:
  `$GLASS_ALARM_SOUND` > `alarmSoundFile` > bundled `alarmSound` >
  freedesktop `alarm-clock-elapsed.oga`/`bell.oga`. Played via
  `paplay`/`pw-play`/`ffplay`/`aplay` with `alarmVolume` applied where
  the player supports it (aplay has no volume flag — logged). The tone
  **repeats until Snooze/Dismiss**, capped at 5 min. `alarmSound:
  "none"` or volume 0 is intentional silence. No file or no player =
  logged no-op, never faked. (Clock's timer-sound *name* setting is a
  different setting and is not used here.)
- **Countdown timer**: a running persisted timer rings here at its
  `endAtMs` even while Clock is closed — Dismiss-only notification
  (no snooze) plus the `timerSound` tone for up to 60 s at
  `alarmVolume`. Same missed rules as alarms (≤ missed window late
  rings, older is logged and left for Clock to report on relaunch,
  first run baselines >2 min), once only via the fired ledger
  (`timer@<endAtMs>`), and a running timer arms the RTC wake like
  an alarm. While the daemon runs, Clock's in-app ring stays
  silent so the timer never rings twice; the Timer pane copy
  states which behaviour is live.
- **RTC wake-from-suspend**: for the next alarm/snooze the daemon
  programs a wake 60 s early, trying in order: (1) direct write of
  `/sys/class/rtc/rtc0/wakealarm` (clear-then-set, readback-verified;
  an earlier foreign wakealarm is left untouched — the machine wakes
  in time anyway — and a later foreign one is never stomped, the
  conflict is recorded); (2) `rtcwake -m no -t <epoch>`; (3) a
  transient systemd **user** timer `glass-alarm-wake.timer` via
  `systemd-run --user --on-calendar=... --timer-property=WakeSystem=true`
  whose service runs `glass-alarmd --wake-ping` (pings the daemon, or
  restarts it detached if it died before suspend). Reprogramming only
  happens when the target/settings change (failures retry after
  15 min). Disabling the last alarm or `wakeFromSuspend` clears our
  wakealarm and stops the timer; a programmed wakealarm is deliberately
  **left in place on daemon shutdown**. Result is logged, kept in
  `alarmd-state.json` `rtc`, shown in Clock and in `Status()`.
  **Privilege limit, honestly:** `wakealarm`/`/dev/rtc` are root-owned
  on a stock system, and a user-manager `WakeSystem=true` timer needs
  that same write — so without packaging help (below) every route can
  fail with EPERM. Failure is recorded/shown, never claimed as success;
  the fallback is firing on resume within the missed window.
- Owns `org.glassos.AlarmDaemon` on the session bus (single instance;
  `Status()`/`Ping()` methods). The Clock UI checks `ListNames` —
  deliberately not `isServiceRegistered`, which would D-Bus-activate
  the daemon — to show running/not-running. While the daemon runs, the
  app's in-window banner stays silent to avoid a double ring.
- `--check` prints alarms, sound resolution and wakealarm state;
  `--wake-ping` is the WakeSystem timer's service command; `--help` too.

## Packaging

Installed by this directory's CMakeLists (so the glass-clock
package ships them together): the daemon binary,
`glass-alarmd.service` (systemd user unit, `Type=dbus`,
`WantedBy=default.target` — deliberately not
`graphical-session.target`, which the Glass session never starts),
`90-glass-clock.preset` in `lib/systemd/user-preset/` enabling the
unit by default in every user session, the D-Bus activation file,
and the three bundled tones (`share/glass-clock/sounds/*.wav`).
Per-user opt-out: `systemctl --user disable glass-alarmd.service`.

Still needed from packaging/ISO work:

1. A player dependency (`pipewire-pulse`/`pulseaudio-utils` for
   paplay, or `ffmpeg`) — without one, ringing is a logged no-op.
2. **RTC wake permission** — pick one, otherwise wake-from-suspend
   will honestly report "not permitted" on a stock install:
   - udev rule granting the seat user write on the RTC wakealarm, e.g.
     `SUBSYSTEM=="rtc", KERNEL=="rtc0", RUN+="/bin/chmod 0666 /sys/class/rtc/rtc0/wakealarm"`
     (simple; any local user can then set wake alarms — the daemon's
     no-stomp rule limits collateral damage), or a dedicated group +
     `0660`; or
   - a root **system** oneshot helper + polkit rule allowing the active
     local user to start only that unit, where the helper validates a
     requested epoch (future, ≤ 8 days) before writing wakealarm.
     (Not implemented here; the daemon's direct/rtcwake/timer routes
     already work the moment permission exists.)
   Also ensure firmware RTC wake is enabled for suspend-to-disk/off;
   suspend-to-RAM (S3) and s2idle honour wakealarm on most hardware.
3. `util-linux` (rtcwake) and systemd ≥ 239 (`--timer-property`) are
   assumed present on Arch; no new hard dependencies were added.

- **Menu-bar state**: every evaluate republishes the
  stopwatch/timer snapshot from `settings.json` to
  `clock/menuBar*` in the shared `glass-ui.conf` store
  (no-change writes suppressed), so a timer finishing while
  Clock is closed flips the published state to finished. The
  shell reader that renders it in the menu bar is shell scope
  and has not landed yet.

## Honest gaps

- RTC wake depends on the permission above and on firmware honouring
  wakealarm; a fully powered-off machine only wakes if firmware RTC
  wake is enabled. Unverified on real hardware — verified here against
  a fake wakealarm file + fake helpers (logic test scenario 5/6).
- Sound needs a player binary; with none installed the notification
  still fires and the no-op is logged.
- Menu-bar stopwatch/timer: the daemon (and Clock) publish
  `clock/menuBar*` anchors to the shared `glass-ui.conf` store
  (`../src/menubarstate.h`); the shell menu-bar reader is still
  to land, so nothing shows in the bar yet.
- If Clock and the daemon write `alarms.json`/`alarmd-state.json` in
  the same instant, the last atomic replace wins (both preserve
  unknown fields/tombstones; the window is tiny and the watcher
  resyncs).

## Build + test

```sh
cmake -S daemon -B /tmp/alarmd-build -DGLASS_ALARMD_TESTS=ON
cmake --build /tmp/alarmd-build
daemon/tests/run-logic-test.sh /tmp/alarmd-build/glass-alarmd \
    /tmp/alarmd-build/fake-notifications
```

The logic test runs temp-HOME scenarios against a private session bus
with a fake `org.freedesktop.Notifications` server (never touching the
real RTC/user manager/player): watcher reschedule, on-time fire +
one-time self-disable, notification Snooze → snooze fire, missed-recent
fires late, missed-old recorded + missed notification without ringing,
no-session-bus honest log, RTC wake programmed at the exact epoch via
fake wakealarm/systemd-run, selected tone at set volume repeating until
Dismiss, foreign-wakealarm no-stomp, wake-off clearing, and missed
clear-tombstone surviving restart, background timer fire +
no-refire on restart + stale/paused timers not ringing (scenario 8).
