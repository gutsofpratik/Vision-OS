# glass-photos — Photos (APPS B1 deepening, 2026-12-18)

macOS-first library on `glass-ui`: unified toolbar + traffic lights,
13px density, hairlines, blue ON, dark + light via Theme, original
drawn icons (no emoji/icon font). GlassWindow root.

Real function, nothing seeded or faked:
- Sidebar: All Photos / Favourites (persisted JSON) / Recents, plus
  Albums = real ~/Pictures subfolders with cover thumbnails + counts;
  New Album creates a real folder. Empty albums still list.
- Justified grid: rows packed by each photo's real aspect ratio (from
  the image header), zoom slider = target row height, search by name,
  sort Name/Date/Size, hover name + favourite heart, right-click menu
  (Open / Favourite / Show in Folder / Move to Trash).
- Viewer: filmstrip, prev/next (buttons + arrow keys), Fit/50/100/200%
  zoom, Esc back to grid.
- Info inspector: name, dimensions, megapixels, format, size, modified,
  folder — from file + header only. EXIF/camera data is NOT read in
  this build and the panel says so.
- Edit panel: brightness/contrast/saturation sliders applied together,
  rotate/flip, centre crops (Square/4:3/3:2/16:9). Every edit writes a
  new "-edited" PNG beside the original; originals are never
  overwritten; animated images are refused, not flattened.
- Move to Trash uses the system trash (freedesktop), with a destructive
  confirm dialog; failures are reported, never silent deletes.

Gaps: no EXIF, no face/people, no iCloud-style sync, no video playback.
Build order: `glass-ui` first, then this package.

Team 4 pass (2026-12-18): Years/Months are real grouped browsing —
group header rows with counts, rows flushed at group boundaries,
Years at a smaller tile target; Library gets its header (title,
count, sort, zoom) instead of a blank band; Screenshots also matches
the folder name; drag-and-drop import copies into ~/Pictures
(never overwriting) with a drop overlay; right-click Add to Album
copies into the album folder; slideshow (play/pause, 3 s), filmstrip
scrolls to the current photo, double-tap toggles Fit/100%, grid
Left/Right/Space, Collections empty state, Imports is its own
section, panel/image fades. Still missing: EXIF, faces/people,
map data, video playback, multi-select, sync.
Finisher audit (2026-12-18): status messages survive refresh (were
overwritten by the photo count); New Album opens the new album;
tile-menu Trash no longer opens the viewer behind the dialog;
leaving the viewer clears the Edit panel; grid shortcuts inert in
Map/Videos/People/Deleted/Collections; sidebar icons plain like
the reference (covers only boxed); Welcome import line is honest
(copy to Pictures / drag in — no File menu exists). Compile +
qmllint 0 + dark/light screenshots in iso/screenshots/apps8/team4/.
Team 3 audit (2026-12-18): favourites save atomic; sidebar
Favourites count/cover only count files that still exist; Recents
cover is the newest photo (was first alphabetically); album names
starting with a dot refused (hidden folder never listed); trash
reports favourites-save failure; 5,000-photo cap surfaced;
minimum window 900x600.
Team 5 polish (2026-12-18): sidebar toggle animates both ways (close
was instant) with the button travelling the edge; Info/Edit panel
slides in and the grid reflows smoothly (row rebuild debounced);
Years/Months group headers share a baseline with a hairline; tile
hover/selection fade (selection ring overlays, image never jumps);
viewer image fade+settle, filmstrip smooth-scrolls and thumbs lift;
panel header close button, Info preview fits the whole photo, Edit
gets Reset + equal-width rotate/flip; search clear; New Album sheet
focuses, disables Create for empty/dot names, shows backend status.
No new dialogs — trash confirm stays the only one. Still missing:
EXIF, faces/people, map, video playback, multi-select, sync.
EXIF camera details (2026-12-18, app-depth chunk): the Info
inspector's "Camera details aren't shown." is gone. `src/exif.cpp`
is a dependency-free, bounds-checked TIFF parser reading the EXIF
block inside JPEG APP1, PNG eXIf and WebP EXIF chunks (header/chunk
walking with seeks — image data is never read). The Camera section
shows only tags the file really carries: camera (make+model
de-duplicated), lens, shutter, aperture, ISO, focal length (+35 mm
equivalent), flash, orientation (when not normal), GPS
location/altitude as coordinates (no map is claimed), description,
software; a Captured row appears when the date comes from EXIF.
Files without readable EXIF say so honestly. Capture-date grouping
now uses the same parser, so PNG/WebP capture dates count too.
Verified: tests/run-exif-test.sh 39/39 (crafted LE JPEG + GPS, BE
PNG, WebP S/W GPS, no-EXIF, corrupt blocks), targeted compile +
qmllint 0. Still missing: faces/people, video playback,
multi-select, sync, maker-note/XMP fields.
Live Text (2026-12-19, app-depth chunk): Settings > Language &
Region > Live Text (shared pref customize/language-live-text in
glass-ui.conf, default on) is enforced in Photos — off hides the
toolbar button and tile-menu entry entirely, closes the inspector
and cancels/drops any job, live via a config-file watch. On: the
Live Text inspector recognises the current photo with the system
tesseract CLI, async with cancel and timeouts (10 s --list-langs,
60 s OCR; the GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS override is
honoured only under GLASS_PHOTOS_TEST_HARNESS=1, batch531), languages from `tesseract --list-langs` at runtime
(locale language first, then eng, plus hin/mar when their
traineddata is installed; osd never). The photo is decoded off
the UI thread (EXIF orientation applied, longest side capped at
4000 px, animated = first frame, labelled) and transcoded to a
temp PNG, so WebP/GIF work too. Recognised text is selectable;
Copy Text copies the selection or all of it. Missing tesseract /
missing language data / timeout / tesseract stderr are shown
verbatim with the install fix (pacman -S tesseract
tesseract-data-eng, tesseract-data-hin/-mar) — no fake OCR.
Verified: tests/run-livetext-test.sh (helpers + fake-tesseract
pipeline + gate/cancel/timeout/missing-tool; real OCR pass runs
only where tesseract is installed). Still missing: in-image text
selection/highlighting (panel text only), faces/people, map view,
video playback, multi-select, sync.
Multi-select (Dec 19, 2026, app-depth chunk): the repeated
"multi-select" gap is closed. macOS grammar in the grid —
plain click replaces, Cmd/Ctrl-click toggles, Shift-click takes
the visible-order range from the anchor, Cmd+Shift-click adds
that range, Ctrl+A selects everything visible, Shift+Left/Right
grows/shrinks the range, Esc deselects (before it clears the
search), Ctrl+Delete trashes the selection. Right-click inside
a multi-selection keeps it and the menu goes plural with the
real count ("Favourite 4 Photos", "Add 4 Photos to …", "Move 4
Photos to Trash"); right-click outside starts a fresh single
selection. Selected tiles ring, with a check badge once more
than one is selected; the header subtitle reads "N selected"
and sort/zoom give way to Favourite/Unfavourite (label from
whether all selected already are), Add to Album…, Move to
Trash and Deselect. Opening one of a selection keeps the set
for the return to the grid. Selection only ever holds visible
photos: narrowing the search prunes it, switching section
clears it, and survivors of a partial batch trash stay selected
so the failure is visible. Rules are pure in `src/selection.*`
(the QML calls them through backend bridges — one definition
of what a click means); batch favourite/add-to-album/trash in
the backend refresh and persist once and count partial success
honestly (already-favourite / already-in-album / missing /
failed are named in the status line, never claimed as done).
QA state: `GLASS_PHOTOS_STATE=multiselect` selects the first
three. Verified: tests/run-selection-test.sh 31/31, full app
CMake build, qmllint 0 warnings, offscreen smoke in the
multiselect QA state with a seeded throwaway HOME, plus a
throwaway backend harness (temp HOME) exercising batch
favourite/copy/trash incl. missing-file and bad-album counts.
Still missing: faces/people, map view, video playback, sync,
rubber-band drag selection, and the shift range follows
visible (reading) order rather than 2-D tile geometry.

Audio descriptions (Dec 19, 2026): Settings > Accessibility >
Audio descriptions is enforced here -- with the row on, opening
a photo speaks its embedded EXIF description, or its name,
capture/modified date, dimensions and camera/lens when it has
none (src/audiodescription.h; spd-say/espeak; GPS coordinates
are never spoken and no scene recognition is claimed). Harness:
tests/run-audiodescription-test.sh, 13 checks.

Duplicates (Dec 19, 2026, app-depth chunk): Utilities >
Duplicates (macOS grammar) finds exact byte-for-byte copies
across the whole library. `src/duplicates.*` groups by size
first and SHA-256-hashes only size collisions (unique-sized
photos are never read; zero-byte files never count; a file
that changes mid-hash is skipped as unreadable), so a resized,
recompressed or edited version of the same picture is NOT
flagged and the view says so. The scan runs off the UI thread
with Cancel/Rescan, goes stale when the library changes, and
each group card names the keeper (favourite first, then an
album copy over a loose one — favourite a copy first to force
it) and every copy a merge would trash, with reclaimable
space. Merge goes through the destructive confirm, then the
backend re-hashes each extra against the keeper at merge
time: a copy edited since the scan is refused and kept,
never trashed on stale evidence; the keeper is never in the
trash set; a favourite mark on a trashed copy transfers to
the keeper; partial results are counted honestly and the
view rescans. QA state: `GLASS_PHOTOS_STATE=duplicates`.
Verified: tests/run-duplicates-test.sh 33/33, a throwaway
backend harness (temp HOME) 18/18 covering scan, edited-copy
refusal, keeper-only/missing-keeper refusal and favourite
transfer, full app CMake build, qmllint 0, offscreen
screenshot in the duplicates QA state with seeded copies.
Still missing: visual-similarity duplicates (near-dupes are
deliberately not claimed), faces/people, map view, video
playback, sync; reclaimable space overstates hardlinked
copies, a merge keeps only one album membership, and the
scan inherits the 5,000-photo library cap.

Map places (Dec 19, 2026, app-depth pass): the Map section is no
longer an honest-empty placeholder. Photos carrying real GPS EXIF
(JPEG/PNG/WebP, signed latitude/longitude now exposed by
src/exif.*) are grouped into ~1 km places by the pure core in
src/places.* -- centroid-coordinate label, count and cover card;
opening a place shows its photos in the normal grid (multi-select
included) with a Places back button. No map tiles are downloaded
and no place names are invented; photos without a usable fix
(including the 0,0 "no fix" sentinel) have no place, and the
empty state says so. GPS header reads are cached per file by
mtime+size across refreshes; the scan inherits the 5,000-photo
library cap. Place cards are Tab-focusable (Return/Space opens).
Verified: tests/run-places-test.sh 17/17, tests/run-exif-test.sh
42/42. Still missing: map tiles/place names (deliberately not
faked), faces/people, video playback, sync.
People & Pets (Dec 19, 2026, app-depth chunk): the section is no
longer an honest-empty placeholder. People/pets are named and
tagged BY THE USER -- there is still no face/pet recognition,
nothing is scanned or uploaded, and the list, empty state, sheet
and Info panel all say so. `src/people.*` is the pure core
(name normalisation/validation, tolerant versioned-JSON parse
that merges duplicate ids/names instead of dropping tags,
exact tag/untag counts, card summary against the live library);
tags persist atomically in people.json beside favourites.json,
mutations roll back on save failure, and an unreadable
people.json refuses mutations rather than being overwritten.
Cards show cover (first live tagged photo), live count and a
"not in library" count for tags whose file was trashed/moved
(the tag is kept, so restoring the file brings it back);
opening a person reuses the normal grid (multi-select included,
with Remove from Person in the header) via a `person:<id>`
album. Tagging routes: tile menu (single toggles with a
checkmark, multi adds with the real count, New Person…), Info
inspector People chips (× untags) + Add to Person… sheet
(existing people or a new name), card …/right-click menu
(Open/Rename…/Remove Person… with a confirm that states the
photos stay). Grid search also matches tagged people; the
People list search filters names. QA states:
`GLASS_PHOTOS_STATE=people` / `=person`. Verified:
tests/run-people-test.sh 40/40, throwaway backend harness
(temp HOME) 31/31 covering create/duplicate/tag counts/person
album/metadata/rename/missing/persistence/remove/unreadable
file, full app CMake build, qmllint 0, offscreen screenshots
of the list and a person grid + Info chips with seeded tags,
all other Photos suites green (livetext harness build line
repaired: it had not compiled since backend gained common/ +
selection/duplicates/places deps). Still missing: face/pet
recognition itself (manual tags only, deliberately not
faked), cover choice (first live tag wins), merge-two-people,
video playback, sync, map tiles/place names.

Merge + cover choice (Dec 19, 2026, app-depth chunk): the last
two People gaps are closed. Card menu "Merge into…" folds a
duplicate person into another (sheet picks the keeper, a confirm
states the tags move and the record is removed, photos stay);
the keeper keeps id/name/tag order, gains the merged tags with
moved vs already-tagged counts in the status, adopts the merged
cover only when it has none, and viewing the merged-away person
lands on the keeper's grid. Cover choice: inside a person's
grid, right-click "Use as Cover Photo" (checked; again clears),
card menu "Clear Cover Photo" when one is chosen. The choice
persists as "cover" in people.json (only a tagged path is ever
stored or read back; older files without the key read exactly
as before), falls back to the first live tag while the chosen
file is out of the library (kept, so restoring brings it back,
and coverChosen never claims the fallback), and dies with its
tag on untag. Rules in src/people.* (mergePeople/setCover).
Verified: tests/run-people-test.sh 55/55 (was 40), full app
CMake build, qmllint 0, offscreen smoke in the people QA state
with seeded duplicate people + a chosen cover. Still missing:
face/pet recognition itself (manual tags only), video playback,
sync, map tiles/place names.
