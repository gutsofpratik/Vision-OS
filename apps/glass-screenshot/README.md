# glass-screenshot — Screenshot (apps B2, deepened)

Status: **deepened 2026-12-18; targeted compile (Qt 6.4.2, against
`build/prefix` glass-ui) + qmllint (0 warnings) + backend harness +
offscreen screenshots (dark + light,
`iso/screenshots/appsB-screenshot*.png`) verified. NOT in the ISO
yet; Arch/VM session test still pending. `spectacle` is not installed
in the sandbox, so live capture itself was not exercised — the
missing-backend path was, and it labels itself honestly.**

macOS-first: capture sidebar (full screen / window / region mode
picker), delay None/5 s/10 s with live countdown overlay and cancel,
13px density, hairlines, blue ON, glass chrome via `glass-ui`,
original icon. Replaces interim placeholder `spectacle` (placeholder
stays until this builds + passes the VM checklist).

Capture is async via spectacle when present (timestamped saves to
~/Pictures, never overwriting; cancelled/failed captures remove any
partial file). Annotate is native: pen / highlight / rectangle /
ellipse / arrow, colours, widths, undo/redo, saved as a separate
"-annotated" PNG at displayed size — the capture is never modified.
Recent captures are the real files in ~/Pictures (thumbnails, click
to annotate). Opening an image path as argv[1] works (desktop
`Exec=... %f` + image MimeTypes). Portal capture and OCR are not
built and are labelled as such.

Build order: `glass-ui` first, then this package
(`packaging/glass-screenshot/PKGBUILD`). Joins
`profile/packages.x86_64` and the `glass-apps` metapackage only
after build + VM pass.

Team 4 pass (2026-12-18): Copy to Clipboard (real QClipboard;
with marks it saves the annotated copy first, then copies that),
"Copy after capture" option, Text label tool, drag-and-drop an
image onto the stage to annotate, recent-capture right-click menu
(Annotate/Copy/Show in Folder/Move to Trash), Ctrl+Z/Shift+Z,
Ctrl+S, Ctrl+C, Ctrl+1/2/3 modes, Return to capture, markup
capsule slide/fade and image fade. Still missing: portal capture
(spectacle is the backend), OCR, crop tool, include-cursor and
save-location options.
Finisher audit (2026-12-18): spectacle delay passed in milliseconds
(was seconds, i.e. 5 s fired after 5 ms); annotated saves no longer
bake the floating markup capsule/label field into the PNG;
copy-after-capture failure is reported; controls row fits at the
minimum window width. Compile + qmllint 0 + dark/light screenshots
in iso/screenshots/apps8/team4/. spectacle absent in sandbox, so
live capture remains unexercised.
Team 3 audit (2026-12-18): spectacle gets stdin from /dev/null so a
prompt can never hang a capture.
Team 5 polish (2026-12-18): controls row anchored left/right (spacer
math removed, Open Image gets an image glyph); stage grows when
recents are empty instead of leaving a dead strip, animated;
markup capsule gains dividers, swatches lift with an outside
selection ring; countdown pulses; recent cards lift on hover;
status bar gets a state dot. Sub-dialogs only where mac grammar
asks: recent-capture trash and Clear Marks now confirm. Still
missing: portal capture (spectacle backend), OCR, crop tool,
include-cursor and save-location options; spectacle absent in
sandbox so live capture remains unexercised.
Crop + keyboard pass (2026-12-18): Crop tool in the markup capsule —
drag handles / draw a new selection over the displayed image, dimmed
outside + rule-of-thirds + source-pixel size pill, aspect presets
(Free/Original/1:1/4:3/16:9), Full Frame reset, arrows move,
Option+arrows resize, Return exports, Esc cancels (Preview grammar).
Export writes a separate "-cropped" PNG beside the source, never
overwriting and never modifying the original: with no marks the
backend crops the source file at full resolution; with marks the
stage grab is cropped instead (marks baked in, intermediate removed).
Copy while cropping copies the cropped copy. Cropped files appear in
Recent Captures. Colour swatches, recent cards and the refresh
button are Tab-focusable with accent rings; Return-to-capture yields
to a focused control. Still missing: portal capture (spectacle
backend), OCR, include-cursor and save-location options.
Capture Options pass (2026-12-19): Options popover in the controls
row (macOS Screenshot Options grammar) — Save to Pictures (default)
/ Desktop / Documents / Downloads with checkmark + folder path,
Include Mouse Pointer, and Copy after capture (moved in from the
controls row). All three persist in QSettings
(`capture/saveLocation|includePointer|copyAfter`, corrupt values
heal to Pictures/off) via the pure core in `src/captureoptions.*`;
captures land in the chosen folder (created if missing, timestamped,
never overwriting), Include Mouse Pointer passes spectacle
`--pointer` (long form — the short flag changed across releases),
Recent Captures and the toolbar folder button follow the save
folder, and annotated/cropped copies still land beside their source
image. Rows/toggles are Tab-focusable; Return-to-capture is
suppressed while Options is open; `--options` QA arg opens the
popover for offscreen renders. Verified: harness
`tests/run-captureoptions-test.sh` 31 checks 0 failures, targeted
compile clean, qmllint no new warnings (one pre-existing `pts.push`
warning on HEAD too), offscreen dark renders with defaults and with
seeded Desktop+pointer+copy settings (check/toggles/recents label
follow). Still missing: portal capture (spectacle backend), OCR,
spectacle absent in sandbox so live capture (incl. the pointer
flag against a real spectacle) remains unexercised.

Custom save folder (Dec 19, 2026, app-depth pass): Options gains
"Other Folder…" (macOS grammar) -- a FolderDialog picks any folder,
which is validated (absolute, cleaned, never the root), created if
missing, and checked writable before it becomes the save location;
a file/uncreatable/unwritable pick is refused with the previous
location still in force. The custom folder appears as its own
checked row in Save to, persists as capture/customDir, and a
stored custom location whose folder no longer validates heals to
Pictures on load. Captures, Recent Captures and the folder button
follow it; annotated/cropped copies still land beside their
source. The Other Folder row is Tab-focusable. Verified:
tests/run-captureoptions-test.sh 43 checks 0 failures. Still
missing: portal capture (spectacle backend), OCR; spectacle
absent in sandbox so live capture remains unexercised.

Spectacle-parity overlay (Dec 23, 2026, Pratik photo + clarification):
clicking Screenshot no longer opens a black window with a fake
in-window selection (the overlay lived inside the opaque
GlassWindow body). It opens a fullscreen transparent overlay over
the real screen — dim fades in, pill slides up — carrying
Spectacle's options in Vision design: modes Full Screen / Current
Monitor / Active Window / Window Under Cursor / Rectangular
Region, timer None/3/5/10 s or Wait for a Click, Include Mouse
Pointer, Include Window Decorations, Include Pop-up Parents,
Save to, Copy after capture (all persisted). Capture hides this
window and hands the pick to spectacle unchanged (region drag /
window hover on the real screen in its selector); Esc cancels
(launch overlay closes, markup-opened overlay returns); the saved
capture returns as thumbnail card + markup stage. A selector
dismissed with Esc (spectacle exit 0, no file) now reads as
"cancelled", not failure. The duplicate Spectacle launcher entry
is hidden by a NoDisplay shadow in /usr/local/share/applications
(binary + shortcuts untouched). GlassWindow gains bodyTransparent
for overlay windows. Verified: captureoptions harness 56 checks.
