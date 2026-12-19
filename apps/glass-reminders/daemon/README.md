# glass-remindd — Glass Reminders notification daemon

Background notification daemon (C++ / QtCore + QtDBus, no GUI). It
reads the **same** `reminders.json` the Reminders app writes — same
`GlassOS/glass-reminders` AppDataLocation — so due reminders notify
while the app is closed, mirroring `glass-calendard` /
`glass-alarmd`. The daemon **never writes** `reminders.json`.

Unlike Calendar, the daemon does not link the app backend:
`RemindersBackend`'s constructor normalises and may `persist()` on
load, and a daemon must not fight the running app over the file.
There is also no recurrence expansion to share — a repeating
reminder's next occurrence is spawned by the app on completion as a
new item with a new id. So the daemon parses the flat JSON directly
with the same strict validation the backend applies (due is
`yyyy-MM-dd[ HH:mm]`; anything else is skipped, never guessed). A
corrupt `reminders.json` is logged and treated as empty — recovery
stays the app's job.

## Shared format

`$XDG_DATA_HOME/GlassOS/glass-reminders/`:

- `reminders.json` — written by Reminders. An open item's `due`
  fires at that moment; a date-only due anchors at **09:00 local**
  that day (the app's own dueToday / repeat-spawn anchor), never
  midnight. `early` (`"5 minutes before"` … `"1 day before"`) fires
  an **additional** earlier notification — the at-due one still
  fires. Open subtasks with their own `due` fire at that moment,
  naming their parent. Completed items/subtasks and items with no
  due date never fire.
- `reminder-lists.json` — read only for the list name in the
  notification body.
- `remindd-state.json` — daemon bookkeeping `{fired: {key: iso},
  snoozes: {key: {until, count}}, lastError, lastRun}`. Keys are
  `id|due|offsetMinutes` (subtasks `parentId/subId|due|0`), so
  editing a due date or early preference re-arms it, while a title
  edit does not refire. Entries older than 90 days are pruned.

Overrides for tests/debugging: `GLASS_REMINDD_MISSED_MINUTES`
(default 1440), `GLASS_REMINDD_SNOOZE_SECONDS` (default 600).

## Behaviour

- Watches `reminders.json` + `reminder-lists.json` + their
  directory (atomic saves replace the inode) with
  `QFileSystemWatcher`, debounced, and reschedules. Also re-checks
  at least every 60 s, so suspend/resume and clock changes are
  picked up.
- On fire: `org.freedesktop.Notifications` Notify (app
  "Reminders", icon `org.glassos.Reminders`, urgency normal,
  never-expire, **Snooze 10 min** / Dismiss actions) — the same
  pattern as `glass-calendard`. Body names the due moment ("Due in
  15 minutes · 09:30 · Reminders", "Due today", "Overdue · was due
  Fri 19 Dec, 09:30"). Snooze re-fires once per snooze; dismiss
  needs nothing (already marked fired).
- Overdue: an early alert whose reminder is **not due yet** fires
  however overdue it is (daemon was off, or the reminder was
  created inside its early window). An at-due alert fires within a
  **24-hour grace window** — a reminder missed while the machine
  was off is still worth surfacing once — and older ones are
  baselined silently in state, so a first run over years of
  overdue items never produces a notification storm.
- Delivery failure (no session bus, no notification server) is
  logged, retried on the 60 s re-check up to 3 attempts, then
  recorded in `lastError` — never claimed as success. Corrupt
  `remindd-state.json` starts clean and logs (worst case an alert
  inside its grace window fires once more).
- Owns `org.glassos.RemindersDaemon` on the session bus (single
  instance; `Status()` / `Ping()` methods). The Reminders UI
  checks `ListNames` — deliberately not `isServiceRegistered`,
  which would D-Bus-activate the daemon — and labels in the
  inspector whether notifications will actually fire.
- `--check` prints the data dir, stored/open-dated counts, daemon
  running state, next notifications (with the 09:00 date-only
  anchor and `[early]` marks) and state counts, then exits.
  `--help` too.

## Honest limits

- **No Complete action** on the notification: the app holds
  reminders in memory and its next `persist()` would clobber a
  daemon-side completion. Snooze/Dismiss only, until the app
  watches its own file or completion goes through a shared store.
- **No location reminders**: `location` is a saved preference with
  no geofence backend; the daemon does not fake it.
- No wake-from-suspend programming: if the machine is asleep at
  the due moment, the notification fires on resume under the
  overdue rules above.
- Due times are wall-clock local time; there is no time-zone
  support in Reminders itself, and the daemon inherits that.
- Without a session bus the daemon still runs and logs delivery
  failures; single-instance cannot be enforced then (state dedupe
  still prevents refires).

## Packaging

Installed by this directory's CMakeLists (via the glass-reminders
package): the daemon binary, `glass-remindd.service` (systemd user
unit, `Type=dbus`, `WantedBy=default.target` — the Glass session
never starts `graphical-session.target`),
`90-glass-reminders.preset` (enables the unit in every user
session by default; per-user opt-out
`systemctl --user disable glass-remindd.service`), the D-Bus
activation file, and this README as
`share/doc/glass-reminders/daemon-README.md`.

Still needed from the session/ISO side: a notification server in
the session (the shell's own, or any
`org.freedesktop.Notifications` provider). Until the package is in
the ISO, the inspector honestly labels "Notification service isn't
running — due reminders won't notify."

## Tests

`../tests/run-daemon-test.sh` builds this daemon plus a fake
notification server, then runs the daemon on a private session bus
(`dbus-run-session`) against seeded reminders: early, at-due,
overdue-within-grace and subtask notifications fire, snooze
refires, restart dedupes, done/no-due/stale/invalid-due stay
silent, `--check` shows the 09:00 anchor, and `reminders.json` is
byte-identical afterwards.
