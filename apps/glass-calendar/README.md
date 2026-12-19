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
`GLASS_CALDAV_PASSWORD`, else memory-only for the session (typed
again next launch) — the password is never persisted in plaintext,
and the sheet labels which source is in use. Account config (never the password) is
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

Sync hardening pass (2026-12-18, Task A): transient failures
(429/502/503/504, offline-class) retry with backoff+jitter honouring
Retry-After, only for read-only verbs or precondition-guarded
PUT/DELETE; 401 (incl. OAuth/Bearer-only servers), 403, 407 and TLS
failures are named distinctly and stop the sync chain instead of
hammering every calendar/item. A redirect answer to PUT/DELETE is a
failure, never a silent success. An unparseable 207 listing is not
trusted for deletion detection. No unguarded overwrite: PUT/DELETE
without a known etag become a conflict/queued item (412s learn the
server etag via PROPFIND so Keep Mine pushes guarded; only an
explicit Keep Mine with no learnable etag pushes unguarded).
Override-only edits now push (group-dirty), edits during an in-flight
PUT stay dirty (content fingerprint), SEQUENCE bumps per revision,
tombstoned items are not resurrected by the pull, duplicate-UID and
override-only resources are skipped loudly, syncNow/connect during a
run queue a rerun, remove/switch account mid-sync invalidates the run
(generation) and detaches the old account's events/tombstones, and
`lastSync` only advances on a fully clean sync. Plain-http servers
are refused except loopback, and credentials embedded in the server
URL are rejected (they would persist in caldav.json). A plaintext
password file from older builds is read into memory once and deleted.
Redirects are followed manually (read-only verbs, or 307/308 for
PUT/DELETE; credentials stripped cross-host, https downgrade
refused) because Qt's automatic policy converts a redirected PUT to
GET, letting a login-page 200 masquerade as a stored event.
Verified in this pass: standalone compile (Qt 6.4, -Wall -Wextra,
both QtKeychain and no-keychain branches), qmllint parse, and a
functional smoke test against a local CalDAV stub (discovery/pull,
If-Match push + SEQUENCE bump, both-sides-changed conflict with
learned etag, Keep Mine guarded push, garbage-207 listing not
deleting locals, 503+Retry-After retry reported in status, redirect
PUT failing with the edit staying dirty, userinfo/http refusals).
Still needs a real CalDAV server (Radicale/Nextcloud/iCloud) session:
auth challenges, discovery shapes, and server etag behaviour vary.

Multi-day pass (2026-12-19, app-depth chunk): multi-day events are
real end to end (supersedes the "multi-day events" missing notes
above). `endDate` (last day inclusive, "" = single day — the field
CalDAV already round-tripped as DTEND) is now editable in both the
editor sheet and the Day inspector ("Ends" date + day count), with
backend validation (end before start / malformed refused by name;
a timed event may end at an earlier clock time on a later end
date, so overnight events work). Occurrence expansion overlaps
the queried range, so a span shows on every covered day: month
pills (continuations marked "…"), the week/day all-day strip
(multi-day timed events live there, macOS grammar, never as a
timed block each day), agenda ("All day · 24 Dec – 27 Dec · day 3
of 4"), upcoming while still running, search (next or currently
running occurrence), and invitations. Recurring spans repeat per
occurrence (EXDATE removes the whole span; occurrence/following/
series edits keep the span), and the legacy updateEvent keeps the
span instead of stripping it. Verified: tests/run-multiday-test.sh
26/26 PASS (span days, overnight, refusals, recurring + EXDATE,
legacy update, shrink-to-single, reload, search). Still missing:
alert notifications (daemon), time-zone support; a "following"
split's last old occurrence can still span past the split date
(real iCalendar semantics, shown as-is).

iCalendar export/import (Dec 19, 2026, app-depth pass): Calendar
Accounts gains an .ics section (path field + Export…/Import…).
Export writes every event through the same VEVENT/VTODO
conversion CalDAV uses — recurrence, EXDATEs, overrides,
multi-day spans, attendees and unmodelled properties round-trip,
the local colour rides in X-VISION-COLOR — and never overwrites
(a taken name takes "name 2.ics"). Import adds local copies only
(no server resource, never pushed), attaches overrides to their
series (in-file or already here; an orphan override stays a
standalone event), skips duplicates by UID + RECURRENCE-ID, and
counts broken/unexpandable components in the status line instead
of dropping them silently. Verified: tests/run-ics-test.sh 14/14
PASS (round-trip incl. EXDATE/span/colour, suffix naming,
re-import all-duplicates, foreign master+override+broken).
Still missing: alert notifications (daemon), time-zone support.

Alert pass (Dec 19, 2026, app-depth chunk): alert notifications
are real end to end (supersedes the "alert notifications
(daemon)" missing notes above; time-zone support remains).
`alertMinutes` (-1 = none, else minutes before the start, up to
4 weeks) is a backend field editable in both the Day inspector
and the editor sheet (which never had an Alert row); it applies
at series/occurrence/following scope, legacy updateEvent
preserves it, and all-day alerts anchor at 09:00 local. It
round-trips to CalDAV/.ics as a VALARM (first modelled
ACTION:DISPLAY relative TRIGGER becomes the field; audio,
absolute/end-related and repeating alarms ride through verbatim).
Pre-alert "Alert: …" notes lines are not auto-converted at load;
opening the event preselects that alert and drops the note line,
so saving converts it visibly. `daemon/glass-calendard` (systemd
user unit + D-Bus activation, same pattern as glass-alarmd)
watches the same events.json through the app's own backend —
recurrence/EXDATE/override expansion identical — and fires
org.freedesktop.Notifications with Snooze 10 min/Dismiss, even
when Calendar is closed. Overdue alerts fire while the event is
still ahead, or within a 15-minute grace after it starts; older
ones baseline silently (no restart storm). Cancelled/completed/
declined do not alert; delivery failure is logged and bounded-
retried, never faked. The editor labels honestly when the daemon
isn't running (ListNames check, never activates it). The unit is
enabled by default via the shipped systemd user preset
(`90-glass-calendar.preset`, `WantedBy=default.target`;
daemon/README.md).
No wake-from-suspend programming: asleep at alert time = fires on
resume under the overdue rules. Verified:
tests/run-alert-test.sh (18 backend checks + daemon end-to-end on
a private session bus with a fake notification server: due +
recurring fire, snooze refires, restart dedupes,
no-alert/EXDATE/declined/stale silent, --check 09:00 anchor),
multiday + ics regressions PASS, qmllint parse clean (missing-
module warnings only), full CMake build of app + daemon against
a locally built glass-ui, offscreen load with no QML errors.
Still missing: time-zone support.

Time-zone support (Dec 19, 2026, app-depth chunk): the last named
gap is closed. A DTSTART/DTEND/EXDATE/RECURRENCE-ID with a TZID
naming a resolvable zone is now an instant shown in local time
(src/icalendar.* resolveZone: IANA names via Qt tzdata, leading
"/" stripped, common Windows names Outlook writes mapped to IANA),
with the original zone name kept on the event so CalDAV/.ics
export emits that zone's wall time for the same instant. An
unresolvable TZID (e.g. "Customized Time Zone") keeps its wall
time and name verbatim — labelled in the editor sheet ("Zone: …
times shown in your local time"), never silently converted.
RRULE UNTIL with Z converts to local for expansion, and a
datetime UNTIL no longer degrades to the bare date on re-export.
Verified: tests/run-ics-test.sh ALL PASS under TZ=Asia/Kolkata
and TZ=America/New_York (NY + Outlook-name + unknown-zone import,
local-instant display, export round-trip of all three wall
times), qmllint parses (missing-module warnings only). Honest
limits: recurrence expansion still steps in local wall time, so
a foreign-zone series crossing that zone's DST change can drift
an hour from the origin zone's wall clock; VTIMEZONE definitions
for unknown zones are preserved verbatim but not interpreted;
there is no zone picker for new events (they are local, as
before). (Picker landed in the pass below.)

Time-zone picker (Dec 19, 2026, app-depth chunk): the editor
sheet, Day inspector and reminder card gain a searchable Time
Zone picker (IANA zones from Qt tzdata, tzdata plumbing hidden,
UTC kept; "Local (…)" is the default for new events). The
date/time fields are wall time in the picked zone; the backend
(`add/updateEventEx` trailing `tzid`) converts to the existing
local-wall storage with the zone kept, so CalDAV/.ics export
emits the picked zone's wall time and picking the local city
explicitly stores that IANA name instead of floating. Changing
the zone on an existing event converts the fields and keeps the
same moment; on a new event the typed wall time is reinterpreted
in the picked zone. An imported Windows/unknown zone name stays
selectable verbatim (unknown = wall time kept as-is, labelled).
All-day events store no zone. DST honesty: a start/end inside a
spring-forward gap is refused by name (never silently shifted),
a fall-back repeat is labelled in the editor and stored as its
second occurrence, and a default end is a real hour across the
jump. The editor shows the local equivalent of a foreign-zone
time. Honest limits unchanged: recurrence expansion steps in
local wall time (a foreign-zone series can drift an hour in
local display after that zone's clock change; the exported
RRULE + TZID DTSTART expands correctly on a server), EXDATE /
override anchors and RRULE UNTIL dates are local occurrence
dates, and VTIMEZONE definitions for unknown zones are preserved
but not interpreted. Verified: tests/run-timezone-test.sh 27/27
PASS (picker list/labels, foreign/UTC/local/explicit-zone
storage, export wall times, gap refusal, ambiguous second
occurrence, default end across DST, conversion round-trip,
zone edit keeping the instant, legacy updateEvent preserving
the zone, all-day/unknown/Windows names, multi-day + recurring
occurrence/following scopes, reload persistence), also under
TZ=America/New_York; ics (TZ=America/New_York), multiday and
alert regressions ALL PASS; qmllint parse clean (missing-module
warnings only); full CMake build of app + daemon against a
locally built glass-ui; offscreen Day-inspector and reminder
screenshots show the Time Zone row ("Local (Asia/Kolkata)")
with no QML errors. The editor sheet row and the search
popover itself were not screenshot-verified (no QA state opens
them).
