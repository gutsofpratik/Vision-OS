# glass-reminders — Reminders

Status: **written 2026-12-18 (chunk C); compile + offscreen screenshot verified in the chunk-C report. NOT in the ISO yet** — parent wires `profile/packages.x86_64` and the `glass-apps` metapackage after review; Arch/VM session test still pending.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Scope: local reminders with due dates.

Real local data only (JSON in the app data folder); nothing seeded or faked. Honest stubs are labelled in the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-reminders/PKGBUILD`).

Debugging team 2 (Dec 18, 2026): repeating reminders now
actually repeat — completing one spawns the next occurrence
(Daily/Weekly/Monthly/Yearly, missed cycles skipped) and keeps
the completed instance, like macOS. Corrupt JSON is moved aside
(`.corrupt-<ts>`) instead of being overwritten; saves are atomic.
Still missing (backend-pending, labelled): notification daemon
(early/location alerts), sync, smart-list rules,
natural-language dates.

Subtasks (Dec 18, 2026): nested checklist per reminder
(`subtasks: [{id, title, done, created, completedAt}]` in the same
JSON). Inspector section adds/toggles/renames (double-click)/
reorders (hover chevrons)/deletes/clears-completed; rows show
`done/total subtasks` plus a progress bar; search matches subtask
titles; completing a parent completes its subtasks (reopening does
not un-finish them), and a repeating parent's next occurrence
starts with the checklist open again. Subtasks do not count toward
smart lists. QA state: `GLASS_REM_STATE=subtasks` opens the
inspector on the first reminder that has subtasks. Not yet:
subtasks on a not-yet-saved reminder (save first — labelled in the
inspector), per-subtask due dates/flags, drag reorder.

Polish8 team4 (Dec 18, 2026): inspector polish — Time toggle really
adds/removes the time part (was a label-only lie), Repeat/Early
Reminder and toolbar Sort are anchored picker popovers with
checkmarks (were cycle-on-click), inspector/main width motion
matched, delete (inspector/context/Delete key) confirms via dialog
since there is no undo, flag/info row buttons quiet until
hover/selection, smart cards + list editor animate, quick-add Row
anchor warning fixed, minimum window size. Screenshots:
`iso/screenshots/polish8/team4/reminders-*-{dark,light}.png`.

Per-subtask due dates + flags (Dec 19, 2026, app-depth chunk C):
subtasks carry `due` + `flagged` in the same JSON (old files
normalise; a hand-edited invalid due is cleared, never trusted).
Inspector rows show a meta line (★ + due label, red when overdue);
hover star toggles the flag, hover calendar opens a due picker
(Today / Tomorrow / Next Week / No Date with checkmark). An open
flagged subtask surfaces its parent in Flagged, an open subtask due
today/overdue in Today, any open subtask due in Scheduled — counts
and the overdue badge follow; list rows name overdue/flagged
subtask counts. A repeating parent's next occurrence keeps subtask
flags and shifts subtask due dates by the same repeat cycles
(date-only stays date-only). Verified:
tests/run-subtask-test.sh 18/18 PASS, targeted compile, qmllint 0,
offscreen screenshot with seeded subtask due/flag data. Still
missing: subtasks on a not-yet-saved reminder (labelled), drag
reorder (chevrons remain), notification daemon, sync.

Natural-language quick add (Dec 19, 2026): the quick-add field
parses date/time/repeat/flag/priority/#tag phrases at the start or
end of the text — `Buy milk tomorrow 9am flagged #groceries`,
`Remind me to call mom next Friday`, `Water plants every Friday
6pm`, `Pay rent on Jan 15`, `Review in 3 days`, `Fix bug urgent` —
with a live `→ "title" · summary` preview under the field showing
exactly what Enter creates. Conservative: mid-title phrases are
never eaten (`Tomorrowland tickets` stays a title), invalid dates
(`Feb 30`, `at 25:00`) and unrepresentable repeats (`every other
week`) stay in the title, a second conflicting date stays too.
Date-only phrases stay date-only; a bare time is today, rolling to
tomorrow once past; bare `Friday` includes today, `next Friday` is
strictly future; no-year month dates roll to next year once past.
Smart-list defaults (Today/Flagged) fill only what the text did not
say. QA state: `GLASS_REM_STATE=quick` seeds the field + preview.
Verified: tests/run-nl-test.sh 52/52 PASS (deterministic clock via
parseQuickAddAt, addQuickItem persistence/defaults/refusal).
Still missing: notification daemon, sync, drag
reorder, NL in the inspector title field, location phrases.

Custom smart lists (Dec 19, 2026, app-depth pass): the
"smart-list rules" gap is closed. A smart list is a named rule set
in reminder-smartlists.json -- flagged-only, priority-at-least,
tag (whole-token, `#work` never matches `#workshop`), due
(any/overdue/today-or-overdue/within 7/within 30/no date), list,
include-completed -- at least one rule required, names unique and
unable to shadow a built-in. Sidebar Smart Lists section with live
counts; the editor panel picks rules with Tab-focusable chips;
matching is ALL rules, live, and open subtasks surface their
parent for flag/due rules like the built-ins. Composing from a
smart list that pins a list lands in that list. Deleting a list
clears that rule (a rule-less smart list is removed); deleting a
smart list never touches reminders. Hand-edited invalid/duplicate
entries are dropped on load. QA states: GLASS_REM_STATE=smart|
smart-edit. Verified: tests/run-smartlist-test.sh 27/27. Still
missing: notification daemon, sync, NL in the
inspector title field, location phrases.

Drag reorder (Dec 19, 2026, app-depth chunk): manual order is
now the default ordering (macOS grammar) -- each reminder carries
`sortOrder` in reminders.json, one global sequence renumbered on
every reorder; files predating it seed from their stored (due)
order so nothing jumps on upgrade, and persist() no longer
due-sorts over a drag. Grip handle on hover/selection drags with
a live insertion indicator + edge autoscroll; dropping in a
filtered view (Today, Flagged, a smart list) slots the reminder
next to the visible neighbour and leaves hidden reminders'
relative order untouched. Ctrl+Up/Down and context-menu Move
Up/Down are the keyboard twin. Due Date / Title / Priority are
view sorts: the manual order is kept underneath but handles and
move shortcuts disable and the subtitle says "sorted by ... --
Manual sort to reorder"; search likewise disables reordering.
New reminders and a repeating reminder's next occurrence append
at the end; completing keeps the manual slot. QA state:
GLASS_REM_STATE=reorder. Verified: tests/run-reorder-test.sh
21/21 (seeding, moves, filtered drag, subtasks/counts, reload),
subtask/smartlist/NL suites still green, targeted compile,
qmllint clean apart from one pre-existing warning, offscreen
screenshot. Still missing: notification daemon, sync, NL in the
inspector title field, location phrases, subtask drag reorder
(chevrons remain; landed below).

Subtask drag reorder (Dec 19, 2026, app-depth pass): inspector
subtask rows gain the main list's grip handle -- drag with a
live insertion indicator (variable-height rows: the boundary
is the count of row midpoints above the pointer), the dragged
row dims, Esc cancels. Backend `reorderSubtask(parent, id,
target, placeAfter)` mirrors `reorderItem` (empty target =
start/end, self/current-slot drops are no-op successes,
unknown parent/subtask/target refused with `error` set and
the order untouched); due/flag/done travel with the subtask
and the order is the stored list order, so it persists and a
repeating parent's next occurrence inherits it. The hover
chevrons remain as the keyboard/accessibility twin. QA state:
GLASS_REM_STATE=subdrag (inspector open, drag in flight).
Verified: tests/run-subtask-test.sh ALL PASS (26 checks, 8
new). Still missing: notification daemon, sync, NL in the
inspector title field, location phrases, subtasks on a
not-yet-saved reminder (labelled).

Notification daemon (Dec 19, 2026): `glass-remindd` (daemon/)
closes the long-standing "notification daemon" gap above. It reads
the same reminders.json (never writes it), watches it debounced,
and fires org.freedesktop.Notifications with Snooze 10 min /
Dismiss while the app is closed: at the due moment (date-only dues
anchor 09:00 local), an additional early notification when `early`
is set, and open subtasks at their own due moment naming the
parent. Overdue at-due alerts fire within a 24 h grace window,
older ones baseline silently (no first-run storm); delivery
failure retries 3x and is recorded, never faked. Systemd user
unit (WantedBy=default.target) + 90-glass-reminders.preset
(enabled by default, per-user opt-out) + D-Bus activation
(org.glassos.RemindersDaemon) install with the package. The
inspector caption now labels honestly whether the service is
running (ListNames check, never activates it). No Complete action
(the app's in-memory persist would clobber it) and no location
reminders (no geofence backend) — both labelled in daemon/README.
Verified: tests/run-daemon-test.sh ALL PASS (early/at-due/
overdue/subtask fire, snooze refires, restart dedupes, done/
no-due/stale/invalid silent, reminders.json byte-identical),
existing nl/reorder/smartlist/subtask suites green, standalone
daemon CMake build + install tree, backend QtDBus compile.
Still missing: sync, NL in the inspector title field, location
reminders, subtasks on a not-yet-saved reminder (labelled),
ISO/session notification-server wiring (parent/packaging).
