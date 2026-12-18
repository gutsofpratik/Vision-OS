# glass-calendar — Calendar

Status: **deepened 2026-12-18 (Apps A subteam 1); compile + qmllint +
offscreen screenshot verified (see `iso/screenshots/apps-a-calendar.png`).
NOT in the ISO yet** — parent wires `profile/packages.x86_64` and the
`glass-apps` metapackage after review; Arch/VM session test still pending.

macOS-first: unified toolbar + traffic lights, segmented Day/Week/Month,
13px density, glass chrome via `glass-ui`, original icon (untouched).

Scope: month grid (adjacent-month days, event pills, today disc), week and
day timelines (all-day strip, overlap lanes, now-line), sidebar mini-month,
six colour calendars with show/hide, upcoming list, agenda inspector,
attached editor sheet (create/edit/delete with confirm, all-day toggle,
start/end validation, location, notes, calendar colour), live search,
keyboard (Ctrl+N/F/T, Ctrl+1/2/3, Ctrl+←/→, Esc), empty states.

Real local data only (JSON in the app data folder); nothing seeded or
faked. CalDAV/account sync is not built yet and is labelled in the UI.
Screenshot seeding, when used for QA, lives in a throwaway HOME only.

Build order: `glass-ui` first, then this package
(`packaging/glass-calendar/PKGBUILD`).

Debugging team 2 (Dec 18, 2026): fixed 23:xx events wrapping
their default end time past midnight (23:30 -> 00:30, now clamped
23:59), corrupt events.json being silently overwritten on next
save (moved aside as `.corrupt-<ts>`, saves are atomic QSaveFile),
"On My Mac" -> "On My Vision", "1 event(s)" plural, alert/repeat
label now honest that occurrences do not recur yet. Still missing
(backend-pending, labelled): CalDAV/account sync, alert notifications (daemon), invitations, multi-day
events, time-zone support. (Recurring-event expansion landed in
the recurrence pass below.)

Polish8 team4 (Dec 18, 2026): exact Calendars/Invitations switch states
with the mini-month pinned to the sidebar bottom in both (no spacer
maths); mini-month chevrons shift the month only; right-click dialog
first (keyboard ↑/↓/Return/Esc, clamped in-window) then the New
Event/Reminder inspector page; Alert/Repeat/Travel/calendar and
reminder Repeat/Priority are anchored picker popovers with checkmarks
(were cycle-on-click); inspector date fields fit + animate open;
editing an event no longer drops its notes; all-day strip grows to 3
rows; search popover + view switches fade in. Screenshots:
`iso/screenshots/polish8/team4/calendar-*-{dark,light}.png`.

Recurrence pass (Dec 18, 2026): real RRULE expansion in the backend
(`FREQ=DAILY|WEEKLY|MONTHLY|YEARLY`, `INTERVAL`, `COUNT`, `UNTIL`,
`BYDAY` incl. ordinal `2TU`/`-1FR`, `BYMONTHDAY` incl. negative,
`BYMONTH`, `BYSETPOS`, `WKST`; unsupported parts are refused with a
named error). DTSTART is always the first occurrence; Jan-31 monthly
skips short months and Feb-29 yearly skips non-leap years (RFC 5545).
Exceptions: EXDATE skipped occurrences (still count toward COUNT,
restorable in the inspector) and edited single occurrences stored as
overrides (`recurrenceId` + `originalDate`). Edit/delete scope in
inspector and editor sheet: This event / This and following (series
split: master truncated with UNTIL, remaining COUNT carried over) /
All events (moving the series start shifts exceptions and override
anchors). Inspector repeat detail: interval, weekly weekday chips,
monthly same-date vs nth-weekday, Ends never/on-date/after-N, live
human summary (`describeRecurrence`), skipped-occurrence list.
Reminders repeat through the same engine (no longer a note). Month
pills/agenda/search show a repeat indicator + summary; search returns
one hit per series dated at its next occurrence. Old events whose
notes say "Repeat: Weekly" (pre-recurrence builds) are NOT
auto-converted — that would guess; re-save them with Repeat set.
Still missing (backend-pending, labelled): CalDAV/account sync,
alert notifications (daemon), invitations, multi-day events,
time-zone support (UNTIL datetimes read as local wall time).

CalDAV pass (Dec 18, 2026): real account sync, no longer labelled
missing. `src/caldav.*` is the transport (PROPFIND discovery:
`/.well-known/caldav` for bare roots → current-user-principal →
calendar-home-set → Depth:1 collections, with principal/home/single-
collection URLs also accepted; REPORT calendar-query; PUT/DELETE).
`src/icalendar.*` parses/serializes VEVENT + VTODO (unfolding,
75-octet folding, TEXT escaping, DATE/UTC/TZID/floating, DURATION,
EXDATE/RECURRENCE-ID overrides grouped by UID in one resource,
ORGANIZER/ATTENDEE params; VALARM, VTIMEZONE and unmodelled
properties ride through verbatim). Sync pull = PROPFIND Depth:1 etag
listing (server-side deletion detection) + REPORT calendar-query
(VEVENT −370d…+1095d, VTODO unbounded); push = DELETE tombstones
then PUT dirty resources, both If-Match guarded (If-None-Match: *
for new). Both-sides-changed and deleted-on-server-edited-here
become named conflicts resolved in Calendar Accounts (Keep Mine /
Keep Server) — never silent overwrites. Invitations sidebar lists
events where someone else is ORGANIZER and the account identity is
an ATTENDEE (New = PARTSTAT NEEDS-ACTION, Replied = the rest, badge
count on the toolbar switch); Accept/Maybe/Decline writes PARTSTAT
and pushes, staying visibly "reply not sent yet" while offline.
Account sheet (gear button / Ctrl+, / sidebar Accounts…): server,
username, invitation email, password; discovered calendars with the
ticked one receiving new events; sync status/errors verbatim.
Password storage: QtKeychain when the build finds Qt6Keychain
(CMake optional, `GLASS_HAVE_QTKEYCHAIN`), else
`GLASS_CALDAV_PASSWORD`, else a 0600 file in the app data folder —
the sheet labels which. Account config (never the password) is
`caldav.json` beside `events.json`. Auth is HTTP Basic/Digest via
the Qt challenge (app passwords where providers require them);
OAuth-only providers (e.g. Google) will refuse honestly with 401.
TLS errors abort and are reported, never ignored; plain-http
servers get an unencrypted warning in the sheet. Known limits:
events outside the VEVENT query window are not pulled (existing
local copies are kept while their href still exists); TZID wall
times are kept as-is (no VTIMEZONE offset maths — UTC converts to
local); RSVP writes PARTSTAT to the resource (no RFC 6638 iTIP
outbox scheduling); a VTODO shows on its DUE date. NOT yet verified
against a live server — static syntax/qmllint sanity only in this
pass; first real-server sync is the test.
