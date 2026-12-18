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
