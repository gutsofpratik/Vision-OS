# glass-notes — Notes

Status: **deepened 2026-12-18 (Apps A subteam 1); compile + qmllint +
offscreen screenshot verified (see `iso/screenshots/apps-a-notes.png`).
NOT in the ISO yet** — parent wires `profile/packages.x86_64` and the
`glass-apps` metapackage after review; Arch/VM session test still pending.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon (untouched).

Scope: three-pane folders / note list / centred editor; folders with
create/rename/delete (notes move to Notes), All Notes + Pinned +
Recently Deleted (restore / delete forever / empty), search across title
and plain-text body, pin, duplicate, move-to-folder chips, rich text
(bold/italic/underline/strike/code/heading/body/bullet/checklist/
check-done/quote via a C++ QTextCursor helper), word + character count,
debounced autosave with Saved time, keyboard (Ctrl+N/F/D, Ctrl+Shift+P,
Ctrl+B/I/U in the editor, Esc), empty states per folder/search/trash.

Real local data only (JSON in the app data folder); nothing seeded or
faked. Screenshot seeding, when used for QA, lives in a throwaway
HOME only.

Folder sync (Dec 18, 2026): user-chosen folder (e.g. one Syncthing,
Nextcloud or a cloud drive mirrors), set from the sidebar Sync
section or the list menu; syncs once at launch and on Sync Now.
Layout: `notes/<id>.json` per note, `attachments/<id>/`,
`folders.json`, `tombstones/<id>.json` for permanent deletions.
Three-way merge against the last-synced hash per note
(`sync-state.json` in the app data folder): one-sided changes
push/pull, both-sided changes preserve the incoming version as a
visible "(conflict copy)" note before the local version takes the
canonical file — never a silent overwrite. All writes atomic
(QSaveFile); a corrupt/invalid file in the folder is reported in
the sidebar and left untouched; a file that changes mid-sync
aborts that note. Locked notes sync as ciphertext only (lock map
+ `.enc` attachments; session plaintext never enters the folder,
even while unlocked here); unlocked notes are readable files in
the folder, stated in the UI. Purge propagates via tombstones;
an edit made after a purge elsewhere wins and is reported as a
conflict. Folder renames/deletions propagate too (records in
`folders.json`, see the Dec 19 chunk below). Honest gaps:
deleting a note file by hand in the folder does not delete
the note (it is re-created — delete in the app), sync is
synchronous (large attachments can pause the UI), tombstones are
kept indefinitely, a missing `.enc` file for a locked-and-shut
note cannot be detected until unlock (its metadata is ciphertext),
and the mirroring service itself is the user's responsibility (no
account/server sync).

Build order: `glass-ui` first, then this package
(`packaging/glass-notes/PKGBUILD`).

Debugging team 2 (Dec 18, 2026): fixed corrupt notes/folders
JSON being silently overwritten on next save (moved aside as
`.corrupt-<ts>`, saves are atomic QSaveFile), folder rename/delete
hiding a folders.json write error behind the notes save,
"On My Mac" -> "On My Vision". Still missing (backend-pending,
labelled): tables editing depth, smart folders. (Sync has
since landed as folder sync, above; tags below.)

Share/export + Lock Note (Dec 18, 2026): share popover (Mail Note
via mailto:, Email as PDF via `xdg-email --attach`, Copy Note with
text+HTML mime, Export as PDF via QPdfWriter / Markdown via
QTextDocument::toMarkdown / Text, save dialog seeded in Documents,
toast confirmation). No account sync exists, so no invite row.
Lock Note: password (>=6 chars) -> PBKDF2-HMAC-SHA256 600k ->
AES-256-GCM (OpenSSL EVP, `src/notecrypto.*`; libsodium is not in
the image, QPdfWriter is QtGui so no new Qt dep — packaging must
add `openssl` to depends). Stored note keeps title/folder/dates
visible (mac grammar); body + attachment metadata are ciphertext
in notes.json, attachment files are `<aid>.enc` at rest. Unlock is
session-only (key + plaintext in memory, edits re-encrypt on
autosave, decrypted attachment copies in a 0700 temp dir swept at
startup and deleted on relock); Lock Now / Lock All / Ctrl+Shift+L,
change password (two-phase re-encrypt), remove lock. Locked-shut
notes show no body/preview/attachment names, don't match body
search, and refuse edit/share/export in the backend too. Forgotten
password = unrecoverable, stated in the sheet. Backend verified by
a 41-check standalone harness (throwaway HOME); in-app QML runtime
+ screenshot still pending parent build.

Polish8 team4 (Dec 18, 2026): Aa style popover rebuilt compact with
typographic previews (Title is now a real, larger style than Heading;
Body resets the mono family) + B/I/U/S and list/quote/code rows;
table toolbar button opens a table menu (insert, add/delete row and
column at the cursor — backend `table-*` kinds; inserted tables get a
shaded header row and equal columns); all toolbar menus anchor to
their actual button (were hardcoded offsets) and scroll when tall;
Move to Folder lives in the note menu (editor chips removed);
selection pill carries selection, text stays primary; note-list
hairlines. Screenshots: `iso/screenshots/polish8/team4/notes-*-{dark,light}.png`.

Tags (Dec 19, 2026, app-depth chunk A): per-note tags, the other
half of the old "smart folders/tags" gap. A tag is a name list on
the note (`tags` in notes.json; 1-40 chars, letters/digits/-/_,
at least one letter, leading `#` stripped, case-insensitive
identity, max 20 per note; invalid/duplicate entries in a
hand-edited or synced file are dropped on load/import). Sidebar
Tags section lists every tag with its count (most-used casing
shown); selecting one lists its notes across folders, composing
from that view creates the note already tagged, and search
matches tag names with or without `#`. Editor chips under the
title add (with suggestions from tags already in use), remove,
and click through to the tag view; sidebar hover renames (merging
onto an existing tag) or deletes a tag everywhere, Recently
Deleted included. Tags are metadata like title/folder: visible
and editable on a locked note, never inside the ciphertext, and
they travel with duplicates and folder sync; Markdown/Text
export gains a hashtag line (PDF unchanged). QA state:
`GLASS_NOTES_STATE=tags`. Verified: tests/run-tag-test.sh 42/42
PASS, targeted compile, qmllint 9 warnings vs 6 at HEAD (the +3
are the pre-existing QVariantMap `.ok` class), offscreen
screenshot with seeded tags in a throwaway HOME (local Qt 6.4
needed the pre-existing `TextEdit.lineHeight` dropped for that
run only — that property is newer-Qt and untouched in tree).
Still missing: tag colours (landed below). (Smart folders
landed below; body
hashtags below that.)

Smart folders (Dec 19, 2026, Task C): saved searches, closing the
other half of the old gap. A smart folder is a named rule set in
`smartfolders.json` — contains-text, tag, folder, pinned-only,
with-attachments, edited-within (today/7/30/90/365 days) — at
least one rule required, names unique case-insensitively and
unable to shadow a pseudo-folder; invalid/duplicate entries in a
hand-edited or synced file are dropped on load/import. Sidebar
Smart Folders section with live counts (hover: edit/delete, delete
confirms and never touches notes); editor sheet with rule pickers;
"Save Search as Smart Folder…" in the list menu seeds the rule
from the current search, and the toolbar search narrows a smart
view further. Matching is ALL rules, live as notes change, over
non-deleted notes; a locked-and-shut note matches visible
metadata only (title/tags/folder/pin/date — body and attachments
are ciphertext until unlocked). Composing from a smart view
applies its folder/tag/pin. Renaming a folder or tag rewrites
criteria pointing at it; deleting one clears that rule, and a
smart folder left rule-less is removed rather than silently
matching everything. Folder sync carries `smartfolders.json`
(union by id, newer `updated` wins, name collisions keep the
local one, corrupt remote file reported and left untouched;
deletion not propagated, like folders). QA states:
`GLASS_NOTES_STATE=smart|smart-edit`. Verified:
tests/run-smart-test.sh 50/50 PASS, tag harness still ALL PASS,
full app CMake build, qmllint 91 warnings vs 86 at HEAD (the +5
are the same pre-existing unqualified-access class; this sandbox
lacks the QtQuick.Dialogs/GlassNotes import paths), offscreen
screenshots of the smart view + editor sheet with seeded data in
a throwaway HOME (QA copy only: pre-existing `TextEdit.lineHeight`
dropped for local Qt 6.4 and a stub QtQuick.Dialogs, neither in
tree). Still missing: smart-folder
deletion does not propagate through folder sync (landed below).

Body hashtags (Dec 19, 2026): a `#name` typed in an unlocked
note's body auto-tags the note. On save — and on load and
folder-sync import, so pre-existing/hand-edited/pulled notes
gain them without an edit and without bumping `updated` (load
merges reach disk on the next save; sync-import merges push
back on the next sync) — hashtags in the plain-text body merge
into the note's
tags, existing/manual tags first with their casing kept,
case-insensitive dedupe, the usual tag rules (1-40 chars,
letters incl. Unicode/digits/`-`/`_`, at least one letter) and
the 20-per-note cap. A `#` counts only at the start of the body
or after whitespace/opening punctuation, immediately before tag
characters: `# Heading`, `example.com/#frag`, `##double` and
digits-only `#123` never tag, and trailing punctuation is
excluded (`#work,` -> work). Additive only: deleting the hashtag
from the body does not remove the tag — remove the chip as well
(a chip removed, or a tag renamed/deleted in the sidebar, while
its hashtag remains in the body reappears at the next save/load).
Locked notes never extract, even while session-unlocked: tags
are plaintext metadata, visible locked-shut and synced as-is, so
extracting would leak decrypted body content into them; tags a
note already carries (manual or auto) stay visible when locked,
and hashtags in a formerly locked body tag once the lock is
removed and the note is next saved/loaded. Export is unchanged
(the hashtag line lists each tag once; the body's own hashtag
stays body text). Verified: tests/run-tag-test.sh 70/70 PASS
(28 new body-hashtag checks), tests/run-smart-test.sh ALL PASS
(51 checks). Still missing: tag colours (landed below).

Tag colours (Dec 19, 2026, app-depth chunk C): each tag may carry
one colour from a fixed 8-colour Finder-grammar palette (red,
orange, yellow, green, blue, purple, pink, gray). Hovering a
sidebar tag row (or right-clicking it) opens a swatch row under
the tag -- ring marks the current colour, x clears it -- and the
colour shows on the sidebar tag icon, the note's tag chips (dot +
label), suggestion chips, and each hashtag in the note-list card.
Stored in `tagcolors.json` as `[{tag, color, updated}]` (palette
name, hex derived; empty color is an explicit clear kept as an
entry so folder sync can propagate it). Folder sync union-merges
`tagcolors.json` by tag name, newer `updated` wins, invalid remote
entries drop, a corrupt remote file is reported and left
untouched. Renaming a tag moves its colour (merging onto an
already-coloured tag keeps the target's), deleting a tag clears
it, and a colour whose tag has no notes is hidden until the tag
returns. Colours are metadata like tags: visible on a locked
note, never in the ciphertext; export is unchanged (plain hashtag
line). QA state: `GLASS_NOTES_STATE=tagcolors` opens the first
tag's palette. Verified: tests/run-tag-test.sh 89/89 PASS (19 new
colour checks), tests/run-smart-test.sh ALL PASS (52 checks),
full app CMake build, qmllint same warning classes as HEAD (+3
unqualified-access from the new Notes calls, the pre-existing
unresolved-import class), offscreen screenshot with seeded
coloured tags (QA copy only: pre-existing `TextEdit.lineHeight`
dropped for local Qt 6.4, not in tree; palette overflow caught
and fixed from that screenshot). Still missing: custom colours
beyond the fixed palette, and a
future-dated remote colour entry wins over a later local clear
until its timestamp passes (same newer-wins clock assumption as
smart folders).

Tag-colour smart rule (Dec 19, 2026, app-depth pass): smart folders
gain a `tagColor` criterion -- a palette colour (note carries a tag
of that colour) or "any" (carries any coloured tag); the editor
sheet picks Any colour / Coloured tag / a palette name, and the
rule chips are now Tab-focusable (Space/Return picks, accent focus
ring). Colours are visible metadata, so a locked-and-shut note
matches on its tags; clearing a tag's colour empties the view live;
unknown colour names are refused on save and cleared (not guessed)
on lenient load/sync import; the criterion travels in
smartfolders.json folder sync like the other rules. Composing from
such a view cannot apply a colour to a new note (it joins the view
once tagged with a coloured tag). Verified:
tests/run-smart-test.sh ALL PASS (61 checks, 9 new).

Smart-folder deletion sync (Dec 19, 2026, app-depth pass):
deleting a smart folder -- or a folder/tag deletion leaving it
rule-less -- records a tombstone (`smartTombstones` in
sync-state.json, recorded even with sync off like a note purge)
and folder sync writes it into the synced `smartfolders.json`
as a `{id, deleted:true, updated}` entry alongside the live
rule sets. Another device removes its copy instead of
resurrecting it in the union; an edit made after the deletion
elsewhere wins and clears the tombstone, like a note edited
after a purge; invalid markers (unsafe id, unparseable time)
delete nothing; a corrupt remote file is still left untouched
and the deletion pushes on a later sync. The delete dialog
says the deletion syncs. Verified: tests/run-smart-test.sh
ALL PASS (70 checks, 9 new). Still missing: tombstones are
kept indefinitely (same as note purges), an older client that
does not know tombstones can still resurrect a deleted smart
folder by re-pushing its live copy (the newer tombstone then
deletes it again on the next sync from an updated client),
and folder deletion/rename did not propagate (landed below).

Folder rename/deletion sync (Dec 19, 2026, app-depth pass):
closing the last folder-sync gap. Renaming or deleting a folder
records it even with sync off (like a note purge), in
`sync-state.json` (`folderRenames`, `folderTombstones`,
`folderUpdated` -- the last create/rename-into/revival time a
tombstone is judged against), and folder sync merges the records
through the synced `folders.json`: live names stay plain strings
(older builds still read the list), with `{name, updated}`
metadata, `{name, deleted:true, updated}` tombstones and
`{from, to, renamed:true, updated}` rename records alongside.
Newer wins, like smart folders: a rename moves the folder, its
notes and smart-folder criteria on the other device (rename vs
rename keeps the newer name and renames the losing target on to
it when untouched since); a deletion removes the folder there
and moves its notes to Notes -- content is never deleted with a
folder, locked notes move still locked, and a note created in
the folder before the deletion arrived lands in Notes instead of
resurrecting it. A deletion newer than a rename deletes the
renamed folder too; recreating or renaming into a deleted name
after the deletion revives it and clears the tombstone (notes
already moved home by the deletion stay home -- nothing is
silently moved back). Invalid markers (bad name/time, the home
folder) delete and rename nothing; a corrupt remote
`folders.json` is reported and left byte-for-byte untouched, as
is one that changes mid-sync; local records push on a later
sync. The delete dialog and rename toast say the change syncs,
and a view pointing at a folder renamed/deleted elsewhere falls
back to All Notes. Verified: smart harness 116/116 PASS (46 new folder checks:
local/remote rename + delete, revival both ways,
rename-vs-rename and delete-vs-rename newer-wins, smart
criteria, locked note, invalid markers, corrupt file), tag
harness ALL PASS, backend+main compile clean with
-Wall -Wextra, qmllint warnings identical to HEAD (71, same
classes; sandbox Qt 6.4 from the apt archive cache -- system Qt
was wiped by a reboot and the full CMake app build could not
configure against the extracted prefix, so that build is still
owed on a restored toolchain). Still
missing: tombstones/rename records are kept indefinitely (same
as note purges); an older client that does not know the records
can still resurrect a deleted/renamed folder by rewriting
`folders.json` as plain strings (the records then re-apply on
the next sync from an updated client); a folder that predates
the records has no `folderUpdated`, so any tombstone deletes it
even if it was in active use on that device (its notes move to
Notes, content intact); and a folder rename/delete racing a
body edit of a note inside it is still a both-changed note, so
the edited version is preserved as a conflict copy rather than
field-merged.
