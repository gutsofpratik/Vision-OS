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
conflict. Honest gaps: folder deletion/rename is not propagated
(union merge resurrects the empty folder; notes are never at
risk), deleting a note file by hand in the folder does not delete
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
Still missing: smart folders/saved searches, tag colours,
hashtags typed in the body do not auto-tag.
