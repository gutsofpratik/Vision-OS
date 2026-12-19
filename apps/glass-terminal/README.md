# glass-terminal — Terminal (B3)

Status: **round-2 code written 2026-12-18, NOT compiled or booted this round** (structural lint only; the 2026-12-17 compile predates these changes and no longer covers them). NOT in the ISO yet; Arch/VM build is still the real session test. Arch/VM build is still the real session test.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Replaces interim placeholder:
`konsole` (placeholder stays until this builds +
passes the VM checklist).

Real command execution via QProcess + user's shell (not a PTY yet: no curses/full-screen apps, labelled in UI). Tabs/split/PTY (forkpty) are the next step; konsole stays interim placeholder.

Build order: `glass-ui` first, then this package
(`packaging/glass-terminal/PKGBUILD`). Joins `profile/packages.x86_64` and the
`glass-apps` metapackage only after build + VM pass.

Round 2 (2026-12-18): real PTY per tab (posix_openpt, interactive shell, job control/Ctrl-C/Ctrl-D, resize via TIOCSWINSZ), tabs (Ctrl+T/W), per-tab command history (↑/↓). No VT screen grid: ANSI stripped, full-screen apps render as scrolling transcript — labelled in UI.

B3 (2026-12-18): split panes (Split Right/Below, Ctrl+Shift+D/E, up to 4
panes, each its own PTY + history + input, active-pane accent border),
5 profiles/themes (Glass Dark/Light, Midnight, Paper, Forest) + font size
persisted in QSettings, find in transcript (Ctrl+F, match count, prev/next
with selection scroll), OSC 0/2 window title + OSC 7 cwd harvested from the
shell, Ctrl+K clear, Ctrl± font. Pane objects mutate in place (revision
counter) so output never recreates a pane and eats typed input. Still no
VT grid — labelled in the footer.

Team-2 pass (Dec 18, 2026): new tab/split inherit cwd (OSC 7);
GLASS_TERMINAL_CWD launch handoff (Files → Open Terminal Here);
broadcast input to all panes; save transcript to ~/Documents
(Ctrl+Shift+S); reopen closed tab (Ctrl+Shift+T); Ctrl+1–4 tab jump;
monospace font cycling + cursor style (block/bar/underline, blinking,
persisted) in the profile panel; visual bell; scrollback cap;
tab-switch fade; real user in title. Still no VT grid (labelled);
paste-warning needs a glass-ui clipboard read API.

Debugging team 2 (Dec 18, 2026): fixed large paste dropping its
tail (PTY master is O_NONBLOCK; write now polls on EAGAIN),
missing/non-executable shell failing silently as exit 127 (now
named before fork, and the child reports exec failure on the tty).
Still missing (backend-pending, labelled in footer): VT screen
grid (full-screen apps are a scrolling transcript), paste-warning
(needs a glass-ui clipboard read API), shell integration marks.

Polish8 team3 (Dec 18, 2026): preferences stay one popover (no
settings window): header + Done, Esc closes and refocuses the pane,
slide/fade from the capsule (reduce-motion aware), aligned 76px
label column for Text size/Font/Cursor, chip hover/press feedback,
and the panel now follows the profile's light/dark (Paper/Glass
Light no longer get a navy slab). Find capsule animates the same way.

Shell integration / prompt marks (Dec 19, 2026): OSC 133 marks are
real — the VT grid records each prompt (A), command start (C) and
finish + exit code (D) in plainText line coordinates that stay
correct as output scrolls into scrollback and as the 2,000-line
cap trims (marks trimmed out are dropped; clear/ED3 invalidates;
alternate-screen marks are ignored; newest 500 kept). UI:
Ctrl+Shift+Up/Down (and View ▸ Previous/Next Prompt) jumps between
prompts with a "Prompt n of m · exit k" status, autoscroll pauses
while jumped back and resumes at the live end / on sending a line,
and the capsule shows the last command's exit status (green 0 /
red non-zero). No marks in a pane = that shell has no integration:
the jump says so instead of doing nothing silently. Snippets ship
in `shell-integration/` (bash/zsh/fish: OSC 133 A/B/C/D + OSC 7
cwd, idempotent, guarded on TERM_PROGRAM=GlassTerminal — the
backend now sets TERM_PROGRAM + GLASS_TERMINAL for shells it
spawns); fish >= 3.6 emits OSC 133 itself. Also fixed: OSC bodies
were round-tripped through Latin-1, mangling non-Latin-1 titles/
cwds — now kept as decoded text. Harness:
`tests/run-vtgrid-test.sh` (29 checks). Still missing: mouse
reporting, wide-char (CJK/emoji) cell widths, paste-warning,
marks inside a shifting scroll region are not adjusted, and the
profile panel's old "no VT grid" line was stale (grid landed
earlier) — corrected.

Wide characters (Dec 19, 2026): the VT grid now measures cell
widths the way applications do (wcwidth-style) — East Asian
Wide/Fullwidth and emoji-presentation symbols occupy two cells
(lead + empty spacer), so CJK/emoji output, prompts and
full-screen apps align and the cursor column the inline input
sits at is correct. Combining/spacing marks, variation
selectors, emoji skin tones, ZWJ sequences and
regional-indicator flag pairs join the previous cell; VS16
widens a one-cell symbol (❤️ ⚠️) when the next cell is free.
Ambiguous-width characters (Greek, box drawing) are one cell,
as in macOS Terminal's default. A wide glyph that cannot fit
in the last column blanks it and wraps whole; overwriting,
erasing, inserting/deleting or resizing through one half of a
pair blanks the other half instead of leaving half a glyph.
plainText/export carry the real characters with no spacer
padding; richText relies on the font's wide glyph advance.
Harness: `tests/run-vtgrid-test.sh` (58 checks, incl. wrap,
overwrite/erase/insert/delete/resize pair-splitting, scrollback
and alternate screen). Honest gaps: this is a width table, not
full grapheme clustering — Indic conjuncts and other complex
clusters advance per base character, and a VS16 symbol with no
free cell to its right stays one cell; private-use (Nerd Font)
icons are one cell. Still missing: mouse reporting,
paste-warning, marks inside a shifting scroll region are not
adjusted.

Mouse reporting + paste (Dec 19, 2026): DECSET 1000/1002/1003
tracking with SGR 1006 encoding (X10 fallback, coordinates
clamped/saturated honestly), wheel incl. horizontal, modifiers,
drag vs hover gating per mode; Shift bypasses capture to text
selection. Bracketed paste (2004, embedded end-markers stripped),
focus reporting (1004, ESC[I/ESC[O on pane focus), and a
multi-line paste warning when bracketed paste is off (first
Paste arms and explains, second sends). Edit ▸ Copy/Paste/Select
All were declared in the menu but unhandled — now wired, plus
Ctrl+Shift+C/V. Harness: tests/run-vtgrid-test.sh (78 checks).
Still missing: urxvt (1015) mouse encoding, marks inside a
shifting scroll region are not adjusted.

urxvt mouse encoding (Dec 19, 2026, app-depth pass): DECSET 1015
now encodes mouse reports as decimal `CSI Cb;Cx;Cy M` with Cb
offset by 32 (release is button 3, modifiers and the motion bit
ride along, as in X10) and no 223-column ceiling, so urxvt-style
apps on wide panes get true coordinates instead of saturated
X10 bytes. SGR (1006) and urxvt (1015) are one encoding slot:
enabling either replaces the other, resetting the active one
falls back to X10 (never to the encoding it replaced), and
resetting an inactive one changes nothing — xterm grammar.
Tracking modes (1000/1002/1003) and their motion gating are
unchanged and shared across encodings. The profile panel no
longer claims urxvt is missing. Harness:
tests/run-vtgrid-test.sh (92 checks, 14 new). Still missing:
marks inside a shifting scroll region are not adjusted.

Scroll-region marks (Dec 19, 2026, app-depth pass): OSC 133
marks now stay glued to their text when a scroll region shifts
lines — insert/delete lines (IL/DL), scroll up/down (SU/SD),
line feed at a partial region's bottom and reverse index at
its top (full-screen included) all remap the prompt and
command-line coordinates independently. A prompt line shifted
out of the region drops its mark; a command line shifted out
becomes unknown (-1) while its prompt survives; marks above,
below or already in scrollback do not move, except that a
top-anchored partial region growing scrollback pushes
below-region marks down by the scrolled count (their
plainText() index really does grow). Alternate-screen shifts
never move main-screen marks, full-screen scrolling raises no
spurious marks-changed signal, and scrollback trimming now
signals the index shift even when no mark itself was trimmed.
Harness: tests/run-vtgrid-test.sh (126 checks, 34 new). Still
missing: sixel/kitty graphics, charset switches are consumed
and ignored, the width table is not full grapheme clustering
(Indic conjuncts advance per base character, a VS16 symbol
with no free cell stays one cell, private-use icons are one
cell), and marks on rows truncated by a shrinking resize are
not adjusted (the grid does not reflow).

Character sets (Dec 19, 2026, app-depth chunk B): charset
switches are no longer consumed and ignored. G0–G3 designation
(ESC ( / ) / * / +, intermediate-byte designators like ESC ( % G
consumed whole), SI/SO and ESC n/o locking shifts into GL, and
SS2/SS3 single shifts are real. DEC special graphics (ESC ( 0)
maps the full line-drawing/symbol set to Unicode — ncurses
borders render as ┌─┐│ instead of lqqqk — and the UK set maps
# → £; other national/ROM sets designate as ASCII rather than
half-mapping. Save/restore cursor (ESC 7/8 and CSI s/u) carries
the charset state, RIS (ESC c) resets it, ESC # 8 (DECALN)
fills the screen with E and homes the cursor, and copied grids
(session storage) keep the state. Harness:
`tests/run-vtgrid-test.sh` (142 checks, 16 new). Verified: full
app build against `build/prefix` glass-ui, offscreen smoke 5 s
clean (no QML touched). Still missing: sixel/kitty graphics,
GR invocation (ESC ~ / } / | — UTF-8 output does not use it),
the width table is not full grapheme clustering (Indic
conjuncts advance per base character, a VS16 symbol with no
free cell stays one cell, private-use icons are one cell), and
marks on rows truncated by a shrinking resize are not adjusted
(the grid does not reflow).

Grapheme clusters (Dec 19, 2026, app-depth chunk A): the width
table is no longer the whole story. Indic conjuncts form one
cell — consonant + virama/linker + consonant (Devanagari,
Bengali, Gurmukhi, Gujarati, Oriya, Tamil, Telugu, Kannada,
Malayalam, Sinhala, Myanmar, Khmer, Balinese, Javanese, Thai
linkers), chained, with following matras joining as before; a
ZWNJ after the linker breaks the conjunct (explicit halant), a
ZWJ keeps it, and a space/digit/punctuation after the linker
ends the cluster and keeps its own cell. Tag characters join
their base, so subdivision flags (black flag + tag letters) are
one wide cell instead of seven. Keycap sequences (digit/#/*,
optional VS16, U+20E3) widen to two cells like other emoji;
VS16 alone still does not widen a digit, and a keycap mark on
a letter stays one cell. A space after a ZWJ is no longer eaten
into the emoji cell. Harness: `tests/run-vtgrid-test.sh` (154
checks, 12 new). Still missing: sixel/kitty graphics, GR
invocation (ESC ~ / } / | — UTF-8 output does not use it), a
VS16 symbol with no free cell to its right stays one cell,
private-use (Nerd Font) icons are one cell, marks on rows
truncated by a shrinking resize are not adjusted (the grid does
not reflow), and clustering beyond the cases above (e.g.
prepend/format characters) is not modelled.

GR invocation + resize marks (Dec 19, 2026, depth chunk):
LS1R/LS2R/LS3R (ESC ~/}/|) are real — U+00A0–U+00FF map
through the G-set invoked into GR where that set defines a
glyph (DEC special positions, UK £), and unclaimed positions
keep the Latin-1 character, so accented UTF-8 text survives.
No GR set is invoked until asked: merely designating G1 never
remaps Latin-1. Save/restore and RIS carry/clear GR like GL.
A shrinking resize now drops prompt marks on truncated main-
screen rows (the saved screen while the alternate is up) and
unknowns a truncated command line, signalling marksChanged;
scrollback marks, growing and cols-only resizes never move
marks. Harness: `tests/run-vtgrid-test.sh` (169 checks).
Still missing: sixel/kitty graphics, a VS16 symbol with no
free cell to its right stays one cell, private-use (Nerd
Font) icons are one cell, the grid does not reflow on resize,
and clustering beyond the cases above is not modelled.

Resize reflow + graphics strings + width/cluster depth
(Dec 19, 2026, app-depth chunk): a column resize now reflows
the main screen + scrollback — soft-wrapped rows (tracked per
row, disconnected by hard newlines, erases and partial-region
shifts) rejoin into logical lines and re-wrap at the new
width, hard lines stay separate, shrink excess moves into
scrollback instead of truncating, grow pulls scrollback back
into the screen, and prompt marks + cursor track their text
(trimmed marks drop, trimmed command lines become unknown).
The alternate screen truncates/pads (apps redraw on SIGWINCH);
rows-only resizes keep the old truncate/pad rule. VS16/keycap
clusters in the last column wrap whole to the next line
instead of staying one cell (occupied next cell mid-line, or
autowrap off, still stays one). Nerd Font icon ranges
(Pomicons, Font Awesome + Extension, Weather, Seti-UI,
Devicons, Codicons, Font Logos, Octicons, Material) are two
cells; Powerline separators and unknown private-use stay one.
Format controls (LRM/RLM, bidi embeddings/isolates, BOM, word
joiner, invisible operators) take no cell, prepend characters
(UAX #29 GB9b) join the following character, soft hyphen
keeps its cell. DCS/APC/SOS/PM strings are consumed whole to
ST (CAN/SUB abort, 4 MiB cap) — a sixel/kitty payload no
longer spews into the grid as text. Sixel (raster attributes
or data-estimated size) and kitty placements (c/r or s/v,
chunked transfers keep first-chunk dimensions) reserve their
real cell area with a labelled placeholder and leave the
cursor below; kitty queries and placements with an id are
answered ENOTSUPPORTED so applications fall back honestly.
DA1 (VT220+colour, no sixel attribute), DSR cursor position
and CSI 14/16/18t window reports answer real geometry (cell
pixels from QML font metrics via the backend). Harness:
tests/run-vtgrid-test.sh (208 checks, 39 new). Still missing:
sixel/kitty image rendering itself (placeholder only — the
rich-text renderer cannot draw images yet), kitty delete by
id, a VS16 symbol with an occupied next cell stays one cell,
and clustering beyond the cases above (e.g. Thai preposed
vowels advance per wcwidth) is not modelled.

Graphics rendering (Dec 19, 2026, app-depth chunk): sixel and
kitty raw RGB/RGBA placements now decode and render into
their cell area as half-block cells (▀/▄, fg/bg sampled
nearest-neighbour: one pixel per cell across, two down) —
sixel palette definitions (RGB percent + HLS), repeat, band
and transparent-background (DCS param 2 = 1) handling; kitty
chunked base64 accumulation, alpha < 128 transparent, OK
replies for raw formats. DA1 now claims sixel (62;4;22).
Kitty PNG/compressed payloads keep the labelled placeholder
with an ENOTSUPPORTED reply. Verified:
tests/run-vtgrid-test.sh 209 checks. Still missing: true
pixel-resolution rendering (needs an image item in the
renderer), kitty PNG decode and delete-by-id, sixel
scrolling-region interaction beyond cell placement.

Kitty delete + PNG/zlib (Dec 19, 2026, app-depth chunk):
kitty placements are now real state, not just cells.
Transmitted images with an id (i=) or image number (I=,
assigned a free id reported in the reply) are stored
(128 images / 32M pixels, oldest evicted); a=t stores
without drawing, a=p places a stored image (ENOENT when
absent, no invented placeholder), retransmitting an id
replaces the image and its placements, and re-placing the
same image+placement id replaces that placement. Every
placement records its cell rectangle plus a snapshot of
the half-block cells it wrote — main-screen placements in
ever-line coordinates, so they follow their cells into
scrollback and across region shifts — and a=d deletes:
d=a/A all visible, d=i/I by image id (with p=, one
placement), d=n/N by image number, d=c/C at the cursor,
d=p/P at cell x/y, d=q/Q cell+z-index, d=x/X crossing a
column (scrollback included), d=y/Y crossing a visible
row, d=z/Z by z-index, d=r/R id range. Deletes blank
exactly the cells still matching the snapshot, so text
typed over an image is never erased; lowercase keeps the
image for re-placement, uppercase frees data no placement
still shows (d=A frees everything unplaced). OK replies
where the protocol expects them, q=1/q=2 honoured, C=1
keeps the cursor at the origin. PNG payloads (f=100)
decode via QImage (QtGui was already linked; its PNG
handler is built in, no plugin) and zlib-compressed
payloads (o=z, raw or PNG) via zlib — new explicit
dependency in CMake/PKGBUILD (pkgrel 10) and the test
harness. Queries now answer OK for PNG/compressed;
undecodable payloads keep the labelled placeholder with
an EINVAL/ENOTSUPPORTED reply, and file/temp/shared-memory
media (t=f/t/s) are refused, never read. Harness:
tests/run-vtgrid-test.sh (248 checks, 39 new). Verified:
full app build in /tmp against build/prefix glass-ui
(ZLIB found and linked); offscreen smoke still blocked by
a pre-existing QML error (TextAreaLike lineHeight, no QML
touched here). Still missing: true pixel-resolution
rendering (needs an image item in the renderer), kitty
animation/virtual placements (U=1)/source-rectangle and
relative placement, placement records are dropped on
resize (stored images survive; apps redraw on SIGWINCH)
and when a scroll region tears a placement, sixel
scrolling-region interaction beyond cell placement.

Kitty source-rectangle + resize survival (Dec 19, 2026,
app-depth chunk): a placement may carry a source rectangle
(x/y/w/h in image pixels, a=T and a=p alike) — only that
rectangle is sampled into the half-block cell area, the
default cell size and placeholder label derive from the
rectangle, w/h of 0 mean "to the edge" and clamp there, and
a corner outside the image (or a negative value) is EINVAL
with nothing drawn while the transmitted image stays stored
whole for a later a=p. Placement records now survive resize
instead of being dropped wholesale: a column reflow remaps
main-screen records onto their re-wrapped cells (exact
logical-line offsets, verified against the cell snapshot,
top rows trimmed by the scrollback cap clip), rows-only and
alternate-screen truncation clip records to the surviving
rectangle, and the saved main screen's records remap while
the alternate is up. A placement the reflow wraps across
rows or tears still loses its record (cells stay as text, a
later delete cannot blank the wrong cells), as does one on
the discarded alternate screen. Harness:
tests/run-vtgrid-test.sh 265 checks, 17 new. Still missing:
true pixel-resolution rendering (needs an image item in the
renderer), kitty animation/virtual placements (U=1) and
relative placement (X/Y cell offsets, parent placements),
sixel scrolling-region interaction beyond cell placement.

Kitty relative placements (Dec 19, 2026, app-depth chunk):
P/Q/H/V are real — a placement positioned from its parent's
top-left by signed cell offsets, cursor never moves (whatever
C says), chains to depth 32 (ETOODEEP past it, spec minimum
is 8), missing/other-screen parent ENOPARENT, cycle
(including self-parent and re-placing an ancestor relative
to its descendant) ECYCLE with the old placement untouched.
Lifetime is tied to the parent: deleting, erasing (ED/
DECALN/clear), tearing in a scroll region, losing in a
resize reflow, retransmitting or evicting the parent deletes
the whole descendant chain and frees a descendant image left
with no placements (lowercase delete included, per spec).
Moving the parent — re-placing it, a scroll-region shift, a
resize — drags descendants to parent origin + H/V by
shifting their snapshot cells. Parts outside the grid clip
on write; the record keeps the true origin so children
chain correctly (a clipped placement's own record can still
be lost in a column reflow, as before). U=1 is now honest:
EINVAL with a parent, ENOTSUPPORTED alone — it was
previously drawn at the cursor as if placed. Also fixed:
a placement below a top-anchored partial scroll region
drifted one ever-line per scroll (record pointed a row off
its cells; delete cleared the wrong row). Harness:
tests/run-vtgrid-test.sh 281 checks, 16 new. Still missing:
true pixel-resolution rendering, kitty animation, virtual
placements (Unicode placeholders), sixel scrolling-region
interaction beyond cell placement.

Kitty virtual placements (Dec 19, 2026, app-depth chunk):
Unicode placeholders are real, closing the "virtual
placements" gap (animation remains). a=T/a=p with U=1 records
the image's placeholder grid (c/r cells, source rectangle,
z-index) without drawing or moving the cursor; an image id
is required (EINVAL without one, ENOPARENT/EINVAL rules for
relative parents unchanged, ENOENT for a=p of a missing
image). Printed U+10EEEE cells render their tile as
half-blocks in richText: foreground colour carries the image
id (indexed 38;5;n = id n, truecolour = r<<16|g<<8|b,
default 0 — indexed provenance is now kept in the cell),
underline colour (SGR 58, also rendered as
text-decoration-color for ordinary underlined text) carries
the placement id (absent/0 = first virtual placement), and
up to three diacritics from kitty's 297-entry table carry
tile row, column and the id's most-significant byte; omitted
row/column/MSB infer from the placeholder to the left.
Placeholder cells are ordinary text: they scroll into
scrollback, reflow, erase and copy as received (plainText
keeps them), ED/clear/resize/scroll never drop the virtual
record, and a=d (all / by id or number / range / z-index)
blanks their rendering without touching the text;
cell-addressed deletes (c/p/q/x/y) do not match virtual
placements, which have no rectangle. A placeholder with no
live virtual placement renders blank, never a glyph.
Harness: tests/run-vtgrid-test.sh 297 checks, 16 new (tiles,
inference, placement id, MSB, prepend-class diacritic,
source rectangle, scrollback, ED, d=a, delete/re-place).
Verified against archroot Qt 6.12.1 via its loader (host Qt
absent after a VM reboot mid-chunk); no QML touched. Still
missing: true pixel-resolution rendering, kitty animation,
sixel scrolling-region interaction beyond cell placement;
virtual-placement z-index is recorded (and deletable by)
but does not reorder rendering — placeholder cells paint in
text order, as their cells do.
