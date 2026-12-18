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
