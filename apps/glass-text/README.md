# glass-text — Text Editor (B3)

Status: **round-2 code written 2026-12-18, NOT compiled or booted this round** (structural lint only; the 2026-12-17 compile predates these changes and no longer covers them). NOT in the ISO yet; Arch/VM build is still the real session test. Arch/VM build is still the real session test.

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Replaces interim placeholder:
`kate` (placeholder stays until this builds +
passes the VM checklist).

Real load/save of a chosen path (type path or ~/Documents/untitled.txt default), word count, dirty state. Portal file dialogs, tabs, syntax highlighting pending; kate stays interim.

Build order: `glass-ui` first, then this package
(`packaging/glass-text/PKGBUILD`). Joins `profile/packages.x86_64` and the
`glass-apps` metapackage only after build + VM pass.

Round 2 (2026-12-18): tabs with per-tab path/dirty state (dirty close needs a second ×), find/replace (next/one/all, case toggle, wrap), Ctrl+S/T/W/F, atomic QSaveFile saves with write-error reporting. Still no portal dialog or syntax highlighting.

B3 (2026-12-18): sidebar (open documents with unsaved dots, outline from
markdown/setext headings + code definitions with click-to-jump, recents,
text files in the current folder), unsaved accent dots on tabs + toolbar,
find/replace with live match count + Previous, word/character/line count +
Ln/Col + language in the status bar, basic syntax tint via a real C++
QSyntaxHighlighter (markdown/code/plain by extension, dark+light,
block-comment and code-fence state), wrap/mono/font-size toggles persisted
in QSettings. Still no portal dialog (path field).

Polish (2026-12-18, apps8 team5): sidebar slide (toolbar title
tracks it), find-capsule fade/scale, tab-pill hover, editor crossfade
on tab switch, dirty-dot pop. Fixes: file argument now opens
(desktop `Exec=glass-text %f` + MimeTypes), programmatic loads /
highlighter passes no longer mark a document dirty, sidebar badge
removed (sat under the close button; dot stays on tab + toolbar).
Compile + qmllint 0; screenshots `apps8/team5/text-{dark,light}.png`.
Team 3 audit (2026-12-18): binary/non-UTF-8 files are refused
instead of being decoded with replacement characters and then
destroyed on save; a failed open no longer creates an empty tab
whose Save would overwrite the unreadable file; closing the window
with unsaved changes needs a second close. Still missing: portal
file dialogs, undo across replace-all, CRLF/encoding preservation,
symlink-following save (QSaveFile replaces the link).

Format preservation (2026-12-18, app-depth chunk): encoding and line
endings are detected on load and re-applied on save — UTF-8, UTF-8
BOM and UTF-16LE/BE (by BOM), dominant LF/CRLF/CR — with the format
shown per tab in the status bar ("UTF-16LE · CRLF"). Saves follow
symlinks to their target (broken links recreate the target; the link
is never replaced, status says "saved through link") and preserve
the file's permissions across the atomic replace. UTF-32 and
truncated UTF-16 are refused honestly. Verified:
tests/run-format-test.sh 17/17 PASS, byte-exact round trips. Still
missing: portal file dialogs, undo across replace-all.

Undoable replace (Dec 19, 2026, app-depth chunk B): Replace and
Replace All now edit the editor's QTextDocument in one backend edit
block (`Doc.replaceRange` / `Doc.replaceAll`) instead of assigning
`editor.text`, which wiped the undo stack — a whole Replace All is
now a single Undo step, Redo replays it, and the menu-bar Edit
Undo/Redo publish real availability (`canUndo`/`canRedo`) and act on
the document. Find next/previous and the "n matches" count share the
same backend search as Replace All (non-overlapping, Unicode case
folding), so the count always equals what Replace All replaces —
"aa" in "aaa" is 1 match, not 2. Dirty state is recomputed against
the last loaded/saved text, so undoing back to the saved content
clears the unsaved dot. Verified: tests/run-replace-test.sh 22/22 PASS (single-undo
replace-all, redo, overlap, needle-in-replacement, bounds, find
wrap), format suite 17/17, targeted compile, qmllint 0. Still
missing: portal file dialogs; undo history does not survive a tab
switch (one shared editor surface — switching reloads the text and
resets the stack, labelled here, not hidden).

Per-tab undo (Dec 19, 2026): undo history now survives tab
switches. One editor surface serves every tab, so the native
QTextDocument stack died on each switch; snapshots (text +
cursor, typing bursts grouped over 900 ms, Replace/Replace All
forced as single steps, 100-step cap) live in the backend keyed
by tab id (src/history.h). Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y and
the Edit menu publish real availability; undoing back to the
saved text still clears the unsaved dot. Verified:
tests/run-history-test.sh 20/20, format 17/17, replace 22/22,
build + qmllint 0 + offscreen smoke. Still missing: portal
file dialogs (path field).

Go to Line (Dec 19, 2026, app-depth chunk): Ctrl+G, clicking
Ln/Col in the status bar, or `--goto` opens a floating capsule
prefilled with the current line. Accepts `12` (selects the whole
line), `12:5` / `12,5` (places the cursor; columns count Unicode
code points), and relative `+5` / `-2` from the cursor line.
Out-of-range targets clamp to the document and the status bar
says "(clamped)"; invalid input stays in the capsule with a
reason. Resolution is pure backend logic (src/goto.h,
`Doc.goToLineTarget`), not QML string math. Verified:
tests/run-goto-test.sh 31/31 PASS. Still missing: portal file
dialogs (path field).

File dialogs (Dec 19, 2026, app-depth chunk): Open (Ctrl+O,
toolbar folder button, `--open`) and Save As (Ctrl+Shift+S,
`--save-as`) use the platform file dialog via QtQuick.Dialogs —
the xdg-desktop-portal chooser where the session provides one,
Qt's own dialog otherwise; the typed path field still works
(Enter opens it). Open takes several files, one tab each, seeded
from the current tab's folder; Save As seeds folder + name and
defaults a missing extension to .txt. URL↔path conversion,
seeding and the same-file check are pure backend logic
(src/filedialog.h, `Doc.dialogSeed` / `localPathFromUrl` /
`samePath`): percent-encoding and "~" round-trip, non-local URLs
are refused, and "~/a.txt", its absolute form and a symlink to
it are one file — it never opens in two tabs, and Save As
refuses to overwrite a file another tab is editing. Verified:
tests/run-file-dialog-test.sh 32/32 PASS, format 17/17, replace
22/22, goto 31/31, history 20/20, build + qmllint 0 + offscreen
smoke. Still missing: nothing labelled — the portal chooser
itself needs the VM session to prove (offscreen falls back to
Qt's dialog, which is the designed fallback, not a failure).

Sort Lines (Dec 19, 2026, app-depth chunk): the format
capsule's sort button (menu labels name the scope) and
Ctrl+Shift+A / Ctrl+Shift+D sort ascending/descending. A
selection expands to whole lines — one ending exactly at a
line start does not pull that line in — and no selection
sorts the whole document. Order is case-folded and natural
(item2 before item10), stable in both directions (descending
inverts the comparison, it does not reverse the list, so
"a"/"A" keep their relative order). A final newline is a
terminator and stays at the end; interior blank lines sort
first ascending. The sorted block stays selected, the status
bar reports the line count, and the whole sort is one Undo
step; already-sorted records no phantom undo and says so.
Ordering is pure backend logic (src/linesort.h,
`Doc.sortLines`), applied via `replaceRange` like Replace.
Verified: tests/run-linesort-test.sh 20/20 PASS, format
17/17, replace 22/22, goto 31/31, history 20/20, file-dialog
32/32, build + qmllint 0 + offscreen smoke. Still missing:
nothing labelled.

Move / Duplicate Lines + icon/shadow audit (Dec 19, 2026):
Alt+Up/Down moves the cursor line or selected block,
Alt+Shift+Up/Down duplicates it, and the format capsule's
Lines menu names the scope (move/duplicate/sort). Block math
is pure backend logic (src/linemove.h, `Doc.moveLines`):
selection expands to whole lines like Sort, cursor-only
keeps its column, the block stays selected for repeats, the
final newline is a terminator in every swap, and the
document edge records no phantom undo — one Undo step via
`replaceRange` under a forced snapshot. Broken-icon audit
fixes within the GlassIcon vocabulary: Save check→download
(the audit's flagged glyph), Replace All refresh→repeat,
Match Case eye→mac find-bar "Aa" toggle (checkbox
semantics), Wrap list→lyrics, Outline note→list, folder
files folder→file; the rejected hicolor app tile + PNG are
deleted and metainfo gains a stock icon, so the MacTahoe
alias is the only app icon. The three floating capsules
(find / go-to / format) gain the glass-ui soft shadow +
specular top edge (specular off under Reduce Transparency);
dirty-dot bounce removed (no bounce on chrome). Search
pill, tab pills, close buttons and Ln/Col are now
keyboard-focusable with Accessible names/press actions;
status-bar language/format hide before squeezing the
status text at minimum width; `selectAndShow` now accounts
for the editor's top margin (Find/Go-to landings scrolled
28px short). Verified: tests/run-linemove-test.sh 25/25,
linesort 20/20, goto 31/31, history 20/20, build +
qmllint 0 + offscreen smoke. Still missing: nothing
labelled; Phosphor system symbols remain the shell team's
spec (docs/LIQUID_GLASS_AND_ICONS_RESEARCH.md §3), and the
portal chooser still needs the VM session to prove.

Depth batch (Dec 19, 2026): Transform menu (upper/lower/title/
sentence case on selection or word at cursor, join lines,
duplicate selection Alt+Shift+D, delete line Ctrl+Shift+K,
select line Ctrl+L, insert date & time) and Cleanup menu (trim
trailing whitespace, tabs↔spaces at the Preferences tab width
2/4/8, remove duplicate lines, squeeze/remove blank lines,
reverse lines, indent/outdent Ctrl+]/Ctrl+[ and Tab/Shift+Tab
over a multi-line selection, ensure final newline) — pure
backend logic (src/transform.h, `Doc.transformText`), one Undo
step each, no phantom undo when nothing changes, scope named
in the labels. Find gains regular expressions (multiline ^/$,
Unicode classes; invalid patterns reported in the capsule,
never silently literal), whole-word, and Find in Selection
(scope captured by the Sel toggle, dropped after a scoped
Replace All so stale offsets are never searched); count, find,
preview and Replace All share one backend match engine, and
with replacement text present the capsule previews the first
match after replacement ($1–$9/$&/$$ expansion for regex, plain
replace stays literal). Encoding menu converts UTF-8 / UTF-8
BOM / UTF-16LE / UTF-16BE and LF/CRLF/CR for the next save,
marking the tab dirty even when the text is untouched.
Statistics sheet (words, characters with/without spaces,
lines, paragraphs, sentences, longest line, reading time, plus
selection counts; status bar shows the selected character
count). Unsaved-changes recovery: dirty tabs snapshot to
AppData/recovery.json (debounced, Preferences toggle, pure
encode/decode in src/recovery.h) and return on launch marked
"recovered unsaved changes"; a clean quit or confirmed discard
clears the snapshot. Reopen Closed Tab Ctrl+Shift+T (text,
saved text, format and dirty state), next/previous tab
Ctrl+PageDown/PageUp, text-size reset Ctrl+0, Recent list
prunes vanished files and gains a clear button. Verified:
transform 36/36, recovery 9/9, replace 33/33 (incl. regex/
whole-word/scope/preview), format/goto/history/linemove/
linesort/file-dialog regressions all pass, cmake build of
glass-ui + glass-text (qmlcachegen) passes, qmllint clean
apart from the sandbox's missing QtQuick.Dialogs module.
Offscreen runtime smoke is blocked in this sandbox by the
missing QtQuick.Effects/Dialogs QML modules — VM session
still owed for that and the portal chooser. Still missing: nothing
labelled; the portal chooser still needs the VM session, and
a format-only conversion (text untouched) is not part of the
recovery snapshot.
Also fixed here: Main.qml at eeb516c did not parse — the
move/duplicate chunk closed the sidebar close-button MouseArea
on its own line but kept the old five-brace delegate close,
closing the root window before the Shortcuts (qmllint/build
syntax error at the first Shortcut). One brace removed; the
file parses and builds again.

Depth batch 2 (Dec 19, 2026): bookmarks per tab (Ctrl+F2 toggle,
F2/Shift+F2 next/previous with wrap, sidebar list, Lines menu);
Find in All Tabs (Tabs toggle in the find capsule — count across
tabs, Replace All across tabs with one forced undo snapshot per
tab, same regex/whole-word engine); Markdown preview pane
(Ctrl+Shift+M, format capsule, Tools menu; Qt MarkdownText,
links open externally); Tools menu — Format/Minify JSON and
Format XML with validation errors naming line/column, Base64
and URL encode/decode (selection else document; invalid or
non-text input refused, nothing changed), Copy SHA-256 of
selection/document, Check Spelling (hunspell, else aspell, when
installed — optdepends; honest "not installed" sheet otherwise,
click a word to jump to it), Compare with File on Disk (unified
diff sheet, added/removed counts), Export as PDF (QPdfWriter,
paginated, Markdown files render formatted). Transform menu
gains Increment/Decrement Number (Alt+=/Alt+-, zero padding,
decimals and 0x hex preserved, hyphen is not a sign) and
Reverse Selection; Cleanup gains Wrap/Unwrap Paragraph (72
columns, selection else paragraph at cursor, list items kept
separate); Lines gains Sort and Remove Duplicates and Sort by
Line Length. Outline is now backend symbol extraction
(src/depth.h): headings outside fenced code plus Python/JS/TS/
Rust/Go/shell/C-like function and class definitions with line
numbers. Statistics gains most-used words and the SHA-256 (of
the selection when there is one) with Copy. Preferences gains
Restore Tabs on Launch (session.json: open paths, cursors and
the current tab; only files that still exist, dirty content
stays recovery's job) and Autosave (Off/30s/1m/5m; only tabs
whose file already exists, at their own path — never a typed
path or a new untitled document). Recovery now also captures a
format-only conversion (savedFormat in the snapshot): converting
encoding/line endings without touching the text survives a
crash and restores as format-dirty. Pure logic in src/depth.h;
verified: tests/run-depth-test.sh 47/47, run-backend-depth-test.sh
(spell via the sandbox's aspell, real %PDF- export, session round
trip), recovery 11/11 incl. format-only, all prior suites pass,
qmllint clean apart from unresolved GlassUI imports in this
sandbox. Still missing: multi-cursor/column selection (the
TextEdit surface has one cursor), spell suggestions/replace
(check + jump only), print dialog (PDF export only); VM session
still owed for the portal chooser and runtime smoke.

Depth batch 3 (Dec 19, 2026): closes the two labelled gaps —
spell suggestions/replace and print — plus editor depth.
Spelling sheet: pick a misspelling for hunspell/aspell pipe-mode
suggestions, Replace that occurrence (offset verified against
the live text first), Replace All whole-word occurrences, or
Ignore the word permanently (remembered in settings, filtered
from future checks, clearable in Preferences). Print (Ctrl+P,
Tools menu) uses the real platform print dialog (QPrintDialog/
CUPS, print-to-file included; Markdown renders formatted like
PDF export; cancelling reports as cancelled) — the app is now a
QApplication linking Qt Widgets/PrintSupport (both in Arch
qt6-base, no new package dependency). New Convert menu in the
format capsule takes over JSON/XML/Base64/URL from Tools and
adds camelCase/snake_case/kebab-case (selection else word at
cursor), Slugify (accents folded), HTML/JSON-string/Unicode-\u/
Hex escape toggles (direction auto-detected; a pure even-length
hex string decodes, anything else encodes), ROT13, TSV/CSV ⇄
Markdown table (simple comma split — quoted CSV commas are not
parsed), Epoch ⇄ ISO date (seconds or milliseconds, naive
input read as UTC), #hex ⇄ rgb()/rgba() colour, and Evaluate
Maths (hand-written parser: + - * / % ^, parentheses,
pi/e/tau, sqrt/abs/floor/ceil/round/sin/cos/tan/log/ln/exp/
min/max/pow; division by zero and unknown names refused).
Transform gains Toggle Comment (Ctrl+/, token by file extension
— unknown types say so instead of guessing), Toggle Quote,
Surround with ( ) / " " / ** ** / ` ` (again unwraps), Insert
UUID and Insert Lorem Ipsum. Lines gains Sort by Last Word
(stable), Shuffle Lines, Number Lines / Remove Line Numbers,
Align Equals Signs (== untouched), Expand Selection
(Alt+Shift+Right: word → sentence → paragraph → bracket
contents → bracket pair → line → document) and Go to Matching
Bracket (Ctrl+Shift+\). Cleanup gains Collapse Repeated Spaces
(indent kept). Tools gains Extract Links, Emails & TODOs sheet
(deduped, click-to-jump, Copy All), Check Brackets (first
mismatch/unclosed named with line, cursor lands on it; brackets
inside strings/comments are counted — no lexer), Detect
Indentation (tabs/spaces/mixed; a 2/4/8 space width also sets
the tab-width preference), Copy File Path, Move Tab Left/Right
(Ctrl+Shift+PageUp/PageDown), and Close Other Tabs / Close
Tabs to the Right (refuses while any target tab is dirty;
closed tabs land on the reopen stack). Statistics gains Flesch
reading ease, grade level and the detected indentation. Pure
logic in src/depth2.h; every edit op is one Undo step with no
phantom step when unchanged. Verified:
tests/run-depth2-test.sh 85/85, run-backend-depth-test.sh 28/28
(real aspell suggestions, ignore filtering, depth2 dispatch),
all prior suites pass, cmake build of glass-ui + glass-text
(qmlcachegen, print linking) passes, qmllint clean apart from
unresolved GlassUI imports in this sandbox. Offscreen runtime
smoke is blocked here by the sandbox's Qt 6.4 (TextEdit
lineHeight needs newer Qt; pre-existing, untouched file). Still missing: multi-cursor/column selection (the
TextEdit surface has one cursor); VM session still owed for the
portal chooser, runtime smoke and the print dialog against a
real CUPS queue.

Depth batch 4 (Dec 19, 2026): Transform gains Invert Case,
Smart Title Case (minor words lowercase unless first/last/after
a colon; acronyms and mixed-case words preserved), Capitalise
Each Line, Split Sentences onto Lines (paragraph breaks kept;
abbreviations like "Mr." split like any full stop — no sentence
lexer), Insert Date, Insert ISO Timestamp, Insert 3 Lorem
Paragraphs and Insert Password (16 characters from the system
CSPRNG, all character classes, ambiguous 0/O/1/l/I excluded;
the status bar names the length, never the password). Cleanup
gains Remove Duplicate Paragraphs (trimmed comparison, first
kept), Number Paragraphs, Make Bulleted List and Add Semicolons
to Lines (blank/already-affixed lines skipped, re-running is a
no-op), Strip Leading Whitespace, Trim Blank Lines at Edges,
and Wrap at 80 / 100 Columns (same reflow engine as 72; the
backend validates the column). Lines gains Sort by First Number
ascending/descending (stable, unnumbered lines last both ways)
and Go to 25% / 50% / 75% of Document (snaps to the line start).
Convert gains Fold Accents to ASCII (case and spacing kept,
unlike Slugify). Tools gains Count Occurrences of Selection
(non-overlapping, case-insensitive like Find's default; refuses
without a selection), Copy Numbers Found and Copy Dates Found
(unique, document order; numbers glued to letters are
identifiers and excluded, dates must be calendar-valid —
ISO, day-first d/m/yyyy and d.m.yyyy, "19 Dec 2026",
"Dec 19, 2026"), Copy Character Codes (selection, else the
character at the cursor; one line per code point, capped at
256 with truncation reported), Copy MD5 / SHA-1 of
selection/document (Statistics sheet shows both too), Copy
File Name, Duplicate Tab (fresh unused untitled path beside
the original, dirty, bookmarks copied — the same path is never
open twice) and Close Tabs to the Left (same dirty-refusal and
reopen-stack rules as Close Other/Right). Pure logic in
src/depth3.h; every edit op is one Undo step with no phantom
step when unchanged. Verified: tests/run-depth3-test.sh 66/66.
Still missing: multi-cursor/column selection (the TextEdit
surface has one cursor); VM session still owed for the portal
chooser, runtime smoke and the print dialog against a real
CUPS queue.

Depth batch 5 (Dec 19, 2026): closes the documented
split-sentences gap — abbreviations ("Mr.", "Dr.", "Fig.",
"No."), initials ("J. R. R. Tolkien"), dotted forms ("e.g.",
"U.S.", "Ph.D.") and decimals no longer split; a boundary
needs a following capital/digit/opening quote, so a sentence
starting lowercase or glued to the previous full stop
("word.Next") still does not split, and a one-letter word
ending a sentence reads as an initial. Lines menu gains Sort
Paragraphs Ascending/Descending (stable, case-folded), Move
Paragraph Up/Down (separator blank lines stay put, the moved
paragraph ends selected, document edge is a no-op with no
phantom undo) and Next/Previous Paragraph (Ctrl+Down/Ctrl+Up;
backwards lands on the current paragraph's start first).
Transform gains Quote/Unquote Lines (toggle), Reverse Word
Order (spacing normalises, line breaks lost) and Insert File
Name / File Path / Time / Long Date. Cleanup gains Join
Paragraphs (every paragraph in scope, unlike cursor-paragraph
Unwrap), Make Checklist, Strip List Markers (bullets,
checkboxes, numbering), Trim Lines (both ends), Remove
Duplicates Keep Last (blank lines always kept), Collapse
Repeated Words ("the the" → "the", punctuation between copies
left alone), and Tabs to Spaces at an explicit 2/4/8 width
instead of only the Preferences width. Convert gains
PascalCase and CONSTANT_CASE, Normalise Punctuation to ASCII
(curly quotes/dashes/ellipsis/NBSP) and its reverse Smarten
Quotes & Dashes (context heuristic — quotes in code curl too,
scope with a selection), Sort Key = Value Lines (contiguous
.env/INI blocks only; comments and blank lines break blocks
and stay put), URL Query ⇄ Key = Value Lines (percent/+
decoding, duplicates kept; a build line without "=" is
refused by number), Flatten JSON to path = value lines
(multi-line strings shown JSON-quoted), and JSON Lines ⇄
JSON Array (invalid line refused by number). Tools gains Copy
Word Counts (top 50 as TSV) and Compare Selection/Document
with Clipboard (same unified-diff sheet, source named in the
title; empty clipboard refused honestly). Statistics gains
unique words, average word length, longest word and speaking
time (130 wpm). Pure logic in src/depth4.h; every edit op is
one Undo step with no phantom step when unchanged. Verified:
tests/run-depth4-test.sh and the extended run-depth3-test.sh
(abbreviation cases) — counts in the batch report. Still
missing: multi-cursor/column selection (the TextEdit surface
has one cursor); VM session still owed for the portal
chooser, runtime smoke and the print dialog against a real
CUPS queue.
