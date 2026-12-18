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
Still missing: notification daemon, sync, smart-list rules, drag
reorder, NL in the inspector title field, location phrases.
