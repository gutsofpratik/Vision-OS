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
faked. Sync and attachments are not built yet and are labelled in the UI.
Screenshot seeding, when used for QA, lives in a throwaway HOME only.

Build order: `glass-ui` first, then this package
(`packaging/glass-notes/PKGBUILD`).

Debugging team 2 (Dec 18, 2026): fixed corrupt notes/folders
JSON being silently overwritten on next save (moved aside as
`.corrupt-<ts>`, saves are atomic QSaveFile), folder rename/delete
hiding a folders.json write error behind the notes save,
"On My Mac" -> "On My Vision". Still missing (backend-pending,
labelled): sync, attachments/photos, Lock Note, share/export
sheet, tables editing depth, smart folders/tags.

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
