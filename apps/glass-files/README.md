# glass-files — Files

Finder-like, macOS-first: unified toolbar (traffic lights +
fullscreen, back/forward history, title + item count, view switcher,
new folder, sort menu, inspector toggle, search), translucent
sidebar (Favourites incl. Recents / Locations / Tags), breadcrumb
path bar + selection status at the bottom, inspector with preview.
No ribbon, no checkboxes, no Windows naming. Original drawn
file/folder artwork (`qml/FileIcon.qml`), no copied assets.

Real now (Dec 18, 2026 Files-team pass):

- **Four views**, persisted, Ctrl+1/2/3/4: **Icons** (large drawn
  icons / image thumbnails), **List** (sortable Name / Date Modified /
  Size / Kind headers, tag dots), **Columns** (Miller columns, preview
  column with tag editing), **Gallery** (async capped thumbnails).
- **Navigation**: back/forward history, breadcrumb path bar (click any
  ancestor), sidebar Recents (real opened-files list, QSettings),
  Home/Desktop/Documents/Downloads/Pictures/Music/Movies, Computer,
  Trash. Missing locations error exactly.
- **Selection**: multi-select (Ctrl/Cmd-click, Shift-range in list),
  Ctrl+A, arrow keys, status bar shows "n of m selected, size".
- **Operations**: context menus (file + background), Open, Quick Look
  (Space; image + text preview, Esc closes), Duplicate (recursive,
  " copy" unique naming), Copy/Cut/Paste via system clipboard
  (x-special/gnome-copied-files cut convention), Rename sheet,
  New Folder sheet (unique name), Move to Trash (never hard-delete),
  Get Info inspector toggle (Ctrl+I).
- **Sort/hidden/search**: sort key + direction persisted; hidden-files
  toggle (Ctrl+H, persisted); in-folder search with optional
  subfolder recursion (capped 2,000 results), also applies in columns.
- **Tags** travel with the file: `user.glass.tags` xattr (comma-joined)
  + verified QSettings index for sidebar/filter; preset colours +
  custom tags in inspector/column preview; dots in every view.
  Filesystems without user xattrs surface the exact OS error.
  Limits: tags don't survive xattr-dropping copies; the sidebar
  index knows files tagged through Glass Files plus whatever
  Find Tags on This Computer discovers (see below).
- **Inspector**: preview (image or drawn icon), name/kind/size,
  Modified/Created/Where/Items/Access metadata rows, tag editing,
  Open / Quick Look / Move to Trash.
- Backend errors show in a banner; nothing is seeded or faked.

Still unwired (labelled, no fake buttons): sharing, operation
journal, spring-loaded folders — B1 depth lands incrementally
in menus/inspector, not as Explorer chrome.

Team-2 pass (Dec 18, 2026): Applications + mounted volumes with eject
(udisksctl, exact errors) in the sidebar; Compress (real store-only
.zip writer) / Extract Here (bsdtar/unzip/tar, traversal-refusing);
batch rename with undo; Make Alias; Copy Path; SHA-256 checksum sheet;
Put Back + Empty Trash (confirm) in Trash; Go to Folder (Ctrl+Shift+G);
Open Terminal Here (GLASS_TERMINAL_CWD handoff); undo journal
(Ctrl+Z: rename/new folder/trash/batch/compress/extract/alias) with
notice banner; view/inspector/Quick Look fade+slide animations
(reduce-motion aware via Theme durations). Still missing: sharing,
spring-loaded folders, Open With chooser, group-by, saved searches.

Debugging team 2 (Dec 18, 2026): fixed empty-selection copy crash
(`urls.first()`), GNOME clipboard payload listing only the first URL,
paste-folder-into-itself infinite recursion, cut-paste same-folder
rename + cross-device cut fallback, rename/batch-rename names with
`/` escaping the folder, tag edit in Recents duplicating every row,
"1 bytes". Still missing (backend-pending, labelled): sharing,
spring-loaded folders, Open With chooser, group-by, saved searches,
disk-wide tag scan.

Polish8 team3 (Dec 18, 2026): sheets only where mac grammar has them
(rename/batch/compress/new-folder/go-to/checksum — trash/open stay
immediate). Rename sheet shows icon+kind/size, selects the base name
(extension unselected), primary disabled when unchanged/empty/`/`;
batch rename gains start-number stepper + live old→new preview;
Compress is now a sheet with editable archive name (backend
`compressPathsAs`, store-only .zip stated honestly, undo intact);
all sheet fields take real focus on open, content width follows the
sheet (no fixed-pixel overflow in narrow windows), one shared
Cancel/primary footer alignment.

Drag-and-drop + dual pane pass (Dec 18, 2026): **Dual pane** —
toolbar toggle / Ctrl+backslash / background menu, persisted; the
second pane is a real second model (`FilesPane`, same backend class)
with its own path, history, filter, view and selection, a draggable
divider, per-pane header, dimmed inactive selection and accent ring
on the keyboard pane. Tab (outside text fields/sheets) or F6, or a
click, switches panes; toolbar, sidebar, path bar, inspector,
menus, sheets and shortcuts act on the active pane. **Drag-and-drop**
— DragHandler sources in list/icons/gallery/columns (multi-selection
drags as one, selection settles on press), `text/uri-list` +
`text/plain` + an internal `application/x-vision-files` marker
(source pane + Option-copy flag), so internal and external drops
both work and other apps can receive the files. DropAreas on pane
backgrounds (labelled Move/Copy/Move-or-Copy overlay), folder rows
and cells, column backgrounds, sidebar favourites/volumes/Trash,
breadcrumb ancestors, and tags (drop tags the files). Semantics:
same-volume move, other-volume copy, Option/Alt-drag copies,
external proposed action honoured; refused into itself/its own
descendant or as a same-folder move; Trash drops are real trashes
(Put Back works). One backend transfer engine behind paste and
drops: unique naming, cross-device move fallback, tag-index
retargeting, undo journal (Ctrl+Z in the destination pane), exact
errors, other pane refreshed after a drop. Not yet: spring-loaded
folders, drag image badge for multi-selection, modifier change
mid-drag (Option is read at press, as DropEvent carries no
modifiers).

Open With pass (Dec 19, 2026): **Open With…** in the context menu
and inspector — a Finder-grammar chooser sheet (recommended apps
for the kind, current default marked, filter, arrows/Return,
double-click, "Show all applications", "Always open this kind
with …"). Backend (`src/openwith.*`) is real freedesktop: scans
`$XDG_DATA_HOME`/`$XDG_DATA_DIRS` `applications/` (user shadows
system, `Hidden` shadows, OnlyShowIn/NotShowIn/TryExec
honoured (NoDisplay handlers stay valid defaults/Open With
recommendations but leave app lists), subdir desktop ids), matches the file's MIME type, its
parent types and `type/*` declarations, orders by
`mimeapps.list` ([Default Applications] first, then [Added
Associations], [Removed Associations] excluded), expands Exec
field codes (%f/%F/%u/%U/%i/%c/%k/%%, quoting, deprecated codes
dropped, %F one launch vs %f one per file, `Path=` working dir),
and "always" writes `$XDG_CONFIG_HOME/mimeapps.list` preserving
existing sections (notice confirms the new default; inspector
"Open with:" row shows it). Folders open via `inode/directory`
(another file manager). `Terminal=true` apps wrap via
xdg-terminal-exec/`$TERMINAL -e` or refuse with the exact reason
(glass-terminal has no command handoff yet). Harness:
`tests/run-openwith-test.sh` (22 checks incl. a real launch).
Still missing: sharing, spring-loaded folders, group-by, saved
searches, disk-wide tag scan, D-Bus-activatable-only apps (no
Exec = not listed), app icons in the chooser (drawn initial tile
until an icon-theme lookup exists).

Context menus per file type (Dec 23, 2026): right-click menus are
built fresh at open time from `src/contextmenu.*` — only actions
that apply to the selection appear; inapplicable actions are
removed entirely, never faded/disabled. An image shows Open,
Open With (submenu of real installed apps for the kind, default
checked, Other… opens the chooser sheet) and Set as Wallpaper
(Desktop / Lock Screen; jpg/png/webp/bmp only, the formats
Settings' Wallpaper picker accepts — imported into
`GlassOS/wallpapers` and written to the shared
`wallpaper/desktop*` / `wallpaper/lock*` store the shell renders,
lock also clearing `wallpaper/lockSame`), and never Browse
Archive / Extract Here / Put Back. Browsable archives (zip/tar)
keep Browse Archive + Extract Here; 7z/rar, folders (no
Checksum), documents, audio/video, executables, unknown and
special files, read-only archive entries, Trash items,
multi-selections and the background menu each get exactly their
applicable set. Harness: `tests/run-contextmenu-test.sh`
(exact item sets per type + QML wiring guard).

Saved searches (Dec 19, 2026, app-depth chunk): Finder smart
folders, closing the "saved searches" gap. More/background menu >
Save Search… (prefilled from the current filter) opens a criteria
sheet — name, name-contains, kind (folders/images/documents/
audio/video/archives/code/other, extension-based like the Kind
column), modified within (24 h/7/30/365 days), minimum size
(1/10/100 MB, 1 GB), exact tag, include-subfolders — scoped to
the folder being shown. Searches live in the sidebar's Saved
Searches section (right-click: Edit… / Delete… with confirm, no
files deleted), persist as JSON in QSettings (stored data is
sanitised on read; duplicates and criterion-less searches are
refused), and evaluate live on every open/reload — nothing is
indexed, so a file created a second ago already matches. The
path bar shows the criteria summary; results cap at 2,000 matches
/ 200,000 scanned with the cap stated in the path bar, hidden
files (incl. inside hidden folders) follow the Show Hidden
toggle, symlinked folders are listed but not descended into, and
a vanished scope errors exactly without disturbing the current
view. Editing a search re-runs any pane showing it (renames are
followed); deleting it returns that pane to the folder underneath.
Honest limits, stated in the sheet: name/kind/date/size/tag only
— no content search (no Spotlight index), minimum size excludes
folders (recursive size is not computed), one scope folder per
search (no "This Mac" whole-disk scope). Logic is pure in
`src/savedsearch.*`; harnesses `tests/run-savedsearch-test.sh`
(37 checks) and `tests/run-savedsearch-model-test.sh` (26 checks,
real files + xattr tag + throwaway QSettings). Verified: full app
build against `build/prefix` glass-ui, qmllint on touched QML
(same 7 pre-existing warnings as HEAD, none new), offscreen
smoke 5 s clean. Still missing: sharing, spring-loaded folders,
group-by, disk-wide tag scan.

Group by (Dec 19, 2026, app-depth chunk): Finder grouping, closing
the "group-by" gap. Sort menu > Group by None / Name / Kind /
Date Modified / Size, persisted per the shared QSettings keys
(unknown stored values normalise to None). Entries order by group
first — fixed group order whatever the sort direction (Today →
Yesterday → Previous 7/30 Days → This Year → Earlier → Unknown
Date by calendar day, A–Z with non-letters under "#" last, Folder
first then alphabetical kinds, Folders → Zero Bytes → Small →
Medium → Large → Huge) — then by the active sort inside each
group. List view draws a header strip on each group's first row
(Qt 6.4 ListView section delegates never instantiate under
`ComponentBehavior: Bound` — verified by harness — so the header
rides in-row via the model's `groupStart` role); Icons/Gallery
follow the group ordering without headers (GridView has no
sections on Qt 6.4), Columns is ungrouped as in Finder. Recents
keeps recency order within each group. Folders group as "Folders"
under Size rather than pretending to be 0 bytes (recursive size
is not computed). Logic is pure in `src/grouping.*`; harnesses
`tests/run-grouping-test.sh` (47 checks, every bucket boundary)
and `tests/run-grouping-model-test.sh` (15 checks, real files,
descending sort, persistence). Verified: full app build against
`build/prefix` glass-ui, qmllint on touched QML (same 7
pre-existing warnings, none new), offscreen smoke 5 s clean with
Group by Kind preset. Still missing: sharing, spring-loaded
folders, disk-wide tag scan, group-by-tags/date-added (no
per-file tag reads in the sort comparator; birth time is not
tracked), group headers in Icons/Gallery.

Sharing & Permissions (Dec 19, 2026, app-depth chunk): the
inspector gains Finder's Get Info section — Owner, Group, Mode
(symbolic + octal from a fresh stat), and Owner/Group/Everyone
rows with Finder access words (Read & Write / Read only / Write
only / No Access) plus Read/Write/Execute toggle chips. Toggles
are real chmod via `setPermissionForRow`, preserving every other
bit including setuid/setgid/sticky (src/permissions.* owns the bit
rules), verified by re-stat, with the exact OS error on failure.
Symlinks are refused (chmod would hit the target) and non-owned
items show who can change them; chips are keyboard-focusable
checkboxes. Harness: tests/run-permissions-test.sh (31 checks).
Still missing: sharing, spring-loaded folders, disk-wide tag scan,
group-by-tags/date-added, group headers in Icons/Gallery, ACLs
(POSIX mode only).

Disk-wide tag scan (Dec 19, 2026, app-depth chunk): More menu >
Find Tags on This Computer closes the "disk-wide tag scan" gap —
items tagged outside Files (copied in with xattrs intact, tagged
by another tool, or known to a lost profile) now reach the
sidebar. `src/tagscan.*` walks the home folder and mounted
volumes (not the root filesystem — system folders cannot carry
user tags, and the completion notice states the scope) off the UI
thread, reading the real `user.glass.tags` xattr; hidden items
count, symlinks are neither descended nor reported (tags belong
to the target), Trash and `~/.cache` are excluded so trashed
items stay gone, and the walk caps at 200,000 items examined /
10,000 found with truncation, unreadable folders and missing
roots named in the notice. Finds union into the QSettings index —
a capped or cancelled scan never prunes known tags — and the
sidebar shows "Searching for tagged items…" while it runs; one
scan at a time across panes. Harnesses:
`tests/run-tagscan-test.sh` (22 checks) and
`tests/run-tagscan-model-test.sh` (20 checks, externally tagged
file discovered + merged + listed, re-scan adds nothing, known
out-of-scope tag survives). Verified against archroot Qt 6.12.1
via its loader (host Qt absent after reboot): both harnesses
pass, saved-search model harness still 26/26, qmllint on touched
QML shows no warnings on the new lines (48 pre-existing, mostly
the ungenerated GlassFiles module); full CMake build not run —
archroot Qt host tools cannot execute under the host loader in
this sandbox. Still missing: sharing, spring-loaded folders,
group-by-tags/date-added, group headers in Icons/Gallery, ACLs;
tag discovery is on-demand only (no background watcher), and
volumes mounted outside /media, /mnt and /run/media are not
walked.

Group by Tags (Dec 19, 2026, app-depth chunk B): Sort menu >
Group by Tags closes the "group-by-tags" gap. An item appears
once, under its earliest tag in Finder order — preset colours
Red → Orange → Yellow → Green → Blue → Purple → Grey (canonical
spelling, so "red" and "Red" share a group), then custom tags
A–Z, then "No Tags" — whatever order the tags are stored in the
xattr. Labels come from the real `user.glass.tags` xattr, cached
per path for the listing (never one read per sort comparison or
header paint; cleared on reload, tag edit and tag scan). Editing
tags while grouped reorders the rows in place instead of
reloading: the pane captures its selected paths and remaps them
(`rowForPath`), so the selection and inspector stay on the same
files mid-edit; the other pane and Recents follow the same rule,
and a finished tag scan re-orders grouped panes for externally
tagged items. Harnesses: `tests/run-grouping-test.sh` (63 checks)
and `tests/run-grouping-model-test.sh` (30 checks, real xattrs,
tag-edit reorder + signals). Verified: full app build against
`build/prefix` glass-ui, qmllint on touched QML (same 7
pre-existing warnings, none on the new lines), offscreen smoke
5 s clean. Still missing: sharing, spring-loaded folders,
group-by-date-added, group headers in Icons/Gallery, ACLs; a
multi-tag item groups under one tag only (it is not duplicated
into every tag's group), and a custom tag literally named
"No Tags" merges with the untagged group.

Group by Date Added (Dec 19, 2026, app-depth chunk): Sort menu >
Group by Date Added closes the "group-by-date-added" gap, with
the same Today/Yesterday/Previous 7/30 Days/This Year/Earlier
ladder as Date Modified. The date is the filesystem birth time
— when the item was created on this volume, the closest record
Linux keeps to Finder's Date Added — stated plainly because it
is not identical: moving an item within the volume does not
reset it, and a filesystem without birth times groups those
items as "Unknown Date" rather than guessing Today. Harnesses:
`tests/run-grouping-test.sh` (71 checks, 8 new) and
`tests/run-grouping-model-test.sh` (33 checks, 3 new: a file
modified in 2020 but created now groups under Today, proving
birth time, not mtime). qmllint on Main.qml shows only the
pre-existing ungenerated-module warnings, none on the new menu
line. Still missing: sharing, group headers in
Icons/Gallery, ACLs; date-added is birth time, so an item
moved into a folder long after creation keeps its creation
bucket.

Spring-loaded folders (Dec 19, 2026, app-depth chunk): the
"spring-loaded folders" gap closes. Resting an accepted drag
over a folder — list/icons/gallery row or cell, Columns entry,
sidebar favourite/volume, breadcrumb ancestor — for 700 ms
opens it in that pane (accent countdown bar along the target's
foot shows the delay), and hovering deeper keeps drilling.
Opening is real navigation (history pushed, Back returns);
Columns instead selects the folder and opens the next Miller
column without moving the root. Drag-leave cancels the pending
open (folder-to-folder replaces it, leaving the first never
cancels the second), Escape cancels it, Space opens at once
(Finder grammar; Quick Look otherwise), and any landed drop
commits it away. Only probe-accepted targets arm, so a folder
refused as a drop destination (itself, its descendant,
same-folder move) never springs; Trash and the folder already
shown never spring, and tags do not spring. One
`SpringLoader` per window owns the state (`qml/SpringLoader.qml`);
folder hover counts now release on delegate destruction too,
since springing destroys the hovered delegate mid-drag and a
stuck count would disable the pane background drop for good.
Harness: `tests/run-springload-test.sh` (10 qmltestrunner
checks: open-after-delay, drag-leave/Escape/drop cancel,
replace, Trash/current refusal, Columns opener, Space,
no-restart on re-arm, drill-down). Verified: full app build
against `build/prefix` glass-ui, qmllint on touched QML (only
the pre-existing unqualified-access class, incl. the new
breadcrumb lines), offscreen smoke 5 s clean. Honest limits:
cancelling the drag after a folder has sprung open does not
bounce the pane back (Back returns; Finder reverts), Escape
during a native drag may be swallowed by the compositor to
cancel the drag itself (which still ends the spring via
drag-leave), the delay is fixed (no Settings slider yet), and
real pointer-drag springing on a compositor is not yet proven
— the state machine is harness-proven, the drag is not.
Still missing: sharing, group headers in Icons/Gallery, ACLs.

ACLs + Kind coverage (Dec 19, 2026, depth chunk): Get Info's
Sharing & Permissions now lists the real POSIX ACL beyond the
mode classes — named users/groups (uid/gid resolved to names),
the mask with effective permissions where it caps an entry, and
folder default ACLs — parsed from `system.posix_acl_access` /
`_default` in `src/permissions.*` (malformed xattrs are refused,
never guessed; filesystems without ACLs say so exactly; a base
ACL adds no rows because it is just the mode bits). Entries are
read-only and labelled so; editing named-user access is not yet
offered. Harness: `tests/run-permissions-test.sh` (46 checks).
Kind words moved to pure `src/filekind.*` with broader coverage
(HEIC/TIFF images, Design, Font, Book, Disk Image, opus/m4b,
tgz, tsx/yaml, Makefile/Dockerfile/CMakeLists.txt/.gitignore as
Code, LICENSE/README as Text; `.dmg` is now Disk Image, not
Application) and matching drawn-icon bands/glyphs in
`qml/FileIcon.qml` (Font shows "Aa"). Harness:
`tests/run-filekind-test.sh` (38 checks). Still missing:
sharing, ACL editing, icon-theme mimetype artwork (drawn bands
until the shell resolver covers mimes), grouped-grid
virtualisation.
Polish pass (Dec 19, 2026, team 2): sidebar rows at canonical
30px height with glyph/label geometry matching SidebarItem
(volumes/saved/tags included), drawn eject glyph, toolbar Copy
Path (copy glyph) and Dual Pane (columns glyph) semantics, search
clear button, list headers aligned over their row columns,
Icons/Gallery empty states mirror List, inspector actions full
width, thumbnails clipped to media radius.


ACL editing (Dec 19, 2026, app-depth chunk): the "ACL editing"
gap closes for the access ACL. Get Info's Access control list
now edits in place — named users/groups, the owning group and
the mask each get Read/Write/Execute chips, named entries get
Remove, and a User/Group + name-or-id field adds a principal
(granted Read, folders also Execute; widen with the chips).
Writes are real `system.posix_acl_access` setxattr, transformed
purely in `src/permissions.*` (canonical serialisation,
structural validation — duplicate ids, mask-without-named and
broken ACLs are refused, never rewritten by guessing) and
verified by re-reading the xattr. Mask rule is setfacl's
default: adding/changing a named or owning-group entry
recalculates the mask as their union so a grant is not silently
capped; editing the mask itself sets an exact cap (effective
perms shown); removing the last named entry drops the mask and
the xattr, restoring the base mode. The Group mode row edits
the mask while an ACL exists, and Get Info says so. Refused
with the exact reason, writing nothing: symlinks, non-owners,
the owner/owning group as a named principal, unknown names,
unsupported filesystems. Harnesses:
`tests/run-permissions-test.sh` (60 checks, 14 new transform/
serialisation) and `tests/run-acl-model-test.sh` (23 checks,
real xattrs end to end incl. refusals and read-only default
rows); qmllint on GetInfo.qml shows only the pre-existing
ungenerated-module warnings. Still missing: sharing,
icon-theme mimetype artwork (drawn bands until the shell
resolver covers mimes), grouped-grid virtualisation; folder
default ACLs are still shown read-only (editing inheritance
is not offered), and there is no recursive apply-to-enclosed
yet.

Default ACL editing (Dec 19, 2026, app-depth chunk): a folder's
default ACL (system.posix_acl_default, inherited by new items)
is editable in Get Info like the access ACL — structured rows
for every entry including owner/everyone (no mode row owns
them there), add/remove named principals, mask rules shared
with the access ACL, and removing the last named entry removes
the xattr instead of storing mode-implied defaults. Default
ACL on a plain file is refused. Verified:
tests/run-permissions-test.sh 61/61,
tests/run-acl-model-test.sh 30/30 (real xattrs on tmpfs).
Still missing: sharing, icon-theme mimetype artwork,
grouped-grid virtualisation.

Apply to enclosed items (Dec 19, 2026, app-depth chunk): the
"no recursive apply-to-enclosed yet" gap closes. Get Info on
a folder gains "Apply to enclosed items" (confirmed first,
irreversible): every enclosed item — hidden included — takes
the folder's access ACL (mode-implied base ACL when no xattr
exists), subfolders also take its default ACL or lose their
own when the folder has none, and plain files never gain
Execute (setfacl capital-X; programs and folders take it
exactly). Aliases are never followed or rewritten, items not
owned by the user are skipped, unreadable folders and
per-item setxattr failures are collected with the exact OS
error; each write is verified by re-reading. Progress text
reports done-of-total while it runs and the final summary
always states applied/folders/files plus skipped/failed
counts, so a partial apply never reads as complete. Pure
rules in src/permissions.* (decision, capital-X transform,
progress/summary words); the walk is synchronous in
FilesModel. Verified: tests/run-permissions-test.sh 69/69,
tests/run-acl-model-test.sh 43/43 (real tmp tree: nested +
hidden items, alias target untouched, stale subfolder
default replaced then cleared, file/alias refusals).
Non-owner skipping is unit-proven (sandbox runs as root, so
no live non-owner item). Still missing: sharing, icon-theme
mimetype artwork, grouped-grid virtualisation.

Icon-theme mimetype artwork (Dec 19, 2026, app-depth chunk):
the "icon-theme mimetype artwork" gap closes for file rows.
src/mimeicon.* turns a file's extension-based mime type into
ordered freedesktop icon-name candidates (exact name, dotted/
flattened vnd.* spellings, de-x'd alias, package/office/script
aliases, type generic; folders -> folder/inode-directory);
FilesModel resolves the first candidate the installed theme
actually has (QIcon::hasThemeIcon, cached per mime + theme)
and exposes it as the iconUrl role / entryForRow / entriesFor
/ infoMap value, served by the image://mimeicon/ provider
(src/mimeiconprovider.*). FileIcon prefers that artwork in
list, Icons, Gallery, grouped grid, columns (rows + preview),
Get Info, Quick Look, Rename and Open With; no theme artwork
(or a failed load) keeps the drawn kind-band icon, never a
broken tile. Verified: tests/run-mimeicon-test.sh ALL PASS
(candidate rules + resolve + provider refusing junk ids +
real Adwaita folder pixmap rendered in this sandbox),
syntax-only compile of touched C++, qmllint no syntax errors
(unresolved-singleton warnings pre-existing; /tmp was full so
no full app build this chunk). Still missing: sharing,
grouped-grid virtualisation; artwork is extension-based (no
content sniffing, so a misnamed file gets its extension's
icon, like its Kind word), app icons in the Open With chooser
still use the drawn initial tile, and a theme switch
mid-session only takes effect for mime types not yet cached.

Content identification (Dec 19, 2026, app-depth chunk): the
"artwork is extension-based (no content sniffing)" gap closes.
`src/contentsniff.*` is pure magic-byte logic (images incl.
AVIF/HEIC brands, PDF, zip/7z/rar/gzip/xz/bzip2/zstd/lz4/tar,
MP3/FLAC/WAV, MP4/MOV/WebM/Matroska, fonts, SQLite, ELF/Mach-O,
shebang scripts; Ogg reports mime only, no Kind claim, and
plain text is never guessed). FilesModel reads a bounded
512-byte head, cached per path+size+mtime, only where the name
says nothing — a generic Kind ("File" / "<EXT> File") takes the
content Kind, theme artwork and image-ness in every view, so
an extensionless PNG lists as an image and a ".bin" zip as an
Archive. Known extensions keep their Kind in listings (Finder
trusts the name in a list, and rows never sniff known files);
Get Info is one file, so it looks inside regardless: a PNG
named ".txt" reports Image with "Identified from its contents;
the name suggests Text" beside it, contentMime in infoMap.
Verified: tests/run-contentsniff-test.sh 47/47,
tests/run-contentsniff-model-test.sh 8/8 (real files through
entryForRow/infoMap), run-filekind-test.sh still 38/38; the
four model harnesses' build lists gained contentsniff.cpp.
qmllint on touched QML: no syntax errors (unresolved-module
warnings pre-existing). Still missing: sharing, grouped-grid
virtualisation, app icons in the Open With chooser (drawn
initial tile), theme switch mid-session for cached mimes;
identification covers the signatures above only — an
extensionless office document (a zip inside) reads Archive,
and a misnamed known-extension file still lists by its name.

Open With app icons + theme-switch invalidation (Dec 19, 2026,
app-depth chunk): the chooser's drawn initial tile is now only
the fallback. Each app row resolves real artwork
(`FilesModel::iconUrlForApp`, candidates pure in
`src/mimeicon.*`): an absolute-path Icon that exists is used
as-is (stat-checked on every chooser open, never cached), else
the first theme name the installed theme actually has — the
Icon key as written, lowercased, extension stripped, spaces
folded, then the desktop-id stem (reverse-DNS names themes
ship, case preserved) and its lowercase, then
application-x-executable. No artwork (or a failed load) keeps
the initial tile, never a broken image. Theme switching
mid-session now invalidates cleanly for app and mime icons
alike: resolution caches were already keyed by theme name,
and icon URLs are theme-stamped
(`image://mimeicon/<theme>/<name>`, provider renders from the
current theme), so QML's pixmap cache cannot serve the old
theme's artwork under the same name; rows already on screen
pick the new artwork up on their next reload, the chooser on
its next open (there is no theme-changed signal to repaint
visible rows in place). Harnesses:
tests/run-mimeicon-test.sh ALL PASS (21 checks, incl. two
fixture themes proving same-name re-render after a switch and
uppercase reverse-DNS provider ids) and
tests/run-openwith-icon-model-test.sh (11 checks, fixture
desktop entries + themes end to end: theme name, absolute
path, missing path -> generic, no Icon -> id stem, switch
re-resolves app + cached mime icon on one model instance,
empty theme -> drawn fallback). Verified against archroot
Qt 6.12.1 via its loader (host Qt absent after a VM reboot
mid-chunk); qmllint on Main.qml shows no syntax errors and no
warnings on the new lines (unresolved-module class
pre-existing). Still missing: sharing, grouped-grid
virtualisation.

System document viewer (Dec 26 2026): `glass-preview` ships in
this package beside `glass-file-portal` as a hidden handler
(`org.glassos.Preview.desktop`, `NoDisplay=true`, no metainfo),
never a Launcher/Search/Dock/Store app. It is the mimeapps
default for PDF, DOCX/PPTX/XLSX, ODT/ODP/ODS, EPUB, RTF and
CSV; Space Quick Look shows the same `src/docview.*` content.
Honest scope: PDF pages are real Poppler renders (declared
`poppler` dependency); Office/ODF/EPUB open in a labelled
reading view (headings, paragraphs, slides in order, sheet
grids with saved values) — layout/fonts/animations are not
reproduced, and legacy binary `.doc/.xls/.ppt` are refused
with the exact reason. Malformed files show an error card.
Harness: `tests/run-docview-test.sh` (generated fixtures).
