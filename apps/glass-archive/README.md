# glass-archive — Archive (apps B2, deepened)

Status: **deepened 2026-12-18; targeted compile (Qt 6.4.2, against
`build/prefix` glass-ui) + qmllint (0 warnings) + backend harness
(zip/tar.gz/7z list, extract, create, traversal refusals) +
offscreen screenshots (dark + light,
`iso/screenshots/appsB-archive*.png`) verified. NOT in the ISO yet;
Arch/VM session test still pending.**

macOS-first: unified toolbar + traffic lights, 13px density,
hairlines, blue ON, glass chrome via `glass-ui`, original icon.
Replaces interim placeholder `ark` (placeholder stays until this
builds + passes the VM checklist).

Drop an archive anywhere in the window (or pass it as argv[1];
desktop `Exec=... %f` + archive MimeTypes) to inspect it in a
contents table (name / kind / size, parsed from unzip/tar/7z verbose
listings, filterable, unsafe rows flagged). Extract to a fresh
folder or beside the archive. Drop files/folders to create
(.zip/.tar/.tar.gz/.tar.xz/.tar.bz2/.7z via zip/tar/7z, format
picker, source sizes totalled, never overwrites, tar entries
relative to each item's folder). Jobs are async with progress
(percent from 7z, files-processed otherwise) and a real cancel;
failures carry the tool's stderr, a failed/cancelled create removes
its partial archive, a failed/cancelled extract removes the
partial files it wrote.

Safety (preserved and strengthened): extract pre-lists every entry
and refuses absolute, drive-letter, backslash or ".."-component
paths, device/fifo entries, link entries pointing outside, entries
writing through an earlier link, and zip archives containing
symlinks (targets unverifiable from a zip listing). Zip-bomb
limits (the Files rule): scoped raw entries judged before writing
(count/total/per-file/ratio/free-space), the landed tree
size-monitored while the tool runs and re-judged after (declared
sizes can lie), partial files removed on failure/cancel/limit
break, tool-option env (UNZIP/TAR_OPTIONS/…) scrubbed, GNU tar
--no-acls/--no-xattrs, capability xattr stripped. Nothing is
written when refused (the GLASS_ARCHIVE_EXTRACT_MAX_* test
caps are honoured only under GLASS_ARCHIVE_TEST_HARNESS=1,
batch536) — harness-verified
(`tests/run-bomb-test.sh`). Password-protected
zip/7z archives pause for their password (see below).

Build order: `glass-ui` first, then this package
(`packaging/glass-archive/PKGBUILD`). Joins
`profile/packages.x86_64` and the `glass-apps` metapackage only
after build + VM pass.

Polish (2026-12-18, apps8 team5): Open/Create crossfade, animated
status-bar height, row hover, list add/remove/displaced transitions,
drop-overlay fade/scale, filter match count + no-match empty state.
Compile + qmllint 0 warnings; screenshots
`iso/screenshots/apps8/team5/archive-{dark,light}.png` (sample.zip).
Team 3 audit (2026-12-18): archive tools get stdin from /dev/null
(encrypted archives fail fast instead of hanging on a password
prompt); extract refuses while another job runs before probing;
create refuses duplicate top-level names that would collide inside
the archive. Still missing: extract probe blocks the UI thread
(up to 30 s on huge archives), zip/7z create embeds
absolute source paths (tar is relative), 7z symlink targets are
not verified, password archives unsupported.

Extract conflicts (2026-12-18, chunk C): extract never overwrites
silently. After the safety probe it lists entries that already exist
in the destination — kind mismatches, existing links (incl. broken
symlinks) and entries blocked by a plain-file ancestor count;
folder-over-folder merges — and pauses, writing nothing, in a
macOS-grammar alert naming the real items (6 + count) with Cancel /
Skip Existing (safe default; unzip -n / tar --skip-old-files /
7z -aos) / Replace (unzip -o / tar / 7z -aoa). No conflicts (always
true for a fresh new folder) extracts at once with no confirm; the
success status names how many items were replaced or skipped. Also
fixed 7z folder detection on builds that omit "Folder = +"
(Attributes "D …"), which the conflict check depends on. Verified:
targeted compile (Qt 6.4.2, build/prefix glass-ui), qmllint 0,
tests/run-conflict-test.sh 43/43 PASS over real zip/tar.gz/7z
fixtures, offscreen screenshot of the dialog on a real conflicting
fixture (`--qa-extract-conflict <archive>`). Arch/VM session test
still pending.

Create paths (2026-12-18, app-depth chunk): zip/7z create now runs
from the sources' common parent folder with relative paths, like
tar — entries are "name" / "sub/name" (scattered sources keep their
relative structure), never absolute home paths. A destination inside
a source folder is refused before writing (the archive would contain
itself), duplicate sources are deduplicated, and dash-named sources
("-notes.txt") archive as paths, not tool switches. Verified:
tests/run-create-test.sh 14/14 PASS + run-conflict-test.sh still ALL
PASS over real zip/tar.gz/7z. Still missing: extract probe blocks
the UI thread, 7z symlink targets not verified, password archives
unsupported.

Password archives (Dec 19, 2026, app-depth chunk C): encrypted
zip/7z now work. Header-encrypted 7z pauses on list; non-header 7z
(entries flagged `Encrypted = +`, labelled password-protected in
the header) and zip (detected via `zipinfo -v` file security
status, "not encrypted" excluded) pause on extract/verify —
before anything is written. The dialog retries in place on a wrong
password; Cancel writes nothing. The password is fed to 7z on
stdin (repeated, since 7z re-prompts per encrypted zip entry and
blocks on EOF), never on argv (encrypted zip extract/verify run
through 7z instead of `unzip -P`), never logged or persisted; it
is kept in memory per archive path for the session so list ->
extract does not re-ask, and forgotten on cancel/wrong attempt.
Creating encrypted archives is not offered. Verified:
tests/run-password-test.sh 21/21 PASS over real header/non-header
7z + password zip fixtures, conflict + create suites still ALL
PASS, targeted compile, qmllint 0, offscreen password-dialog
screenshot (`--qa-password <archive>`). Still missing: extract
probe blocks the UI thread, 7z symlink targets not verified from
the listing, creating encrypted archives.

Async extract probe (Dec 19, 2026, app-depth chunk): the safety /
conflict probe no longer blocks the UI thread. The listing (and, for
zip, the symlink scan and encryption scan) runs as staged child
processes with `busy` + `probing` set, a "Checking … — nothing
written yet" status, listing-lines progress (no fake percent), the
same 30 s per-stage timeout, and Cancel killing the stage process —
nothing is written until the probe passes, and a second
list/extract/create/verify during the probe is refused without
disturbing it. All refusals and pauses are preserved exactly
(unsafe paths, zip symlinks, password pause incl. stdin-only
password, conflict Cancel / Skip Existing default / Replace);
a failed/timed-out zip sub-check still proceeds as before, and a
fresh-folder destination that appears while probing is re-resolved
to the next free suffix instead of being merged into unseen.
Verified: tests/run-probe-test.sh 21/21 PASS (448 MiB-of-zeros
tar.bz2 probe returns in 0 ms, event loop ticks while probing,
cancel writes nothing, unsafe/symlink/corrupt refusals, conflict
pause, mid-probe destination), conflict 43/43 + password 21/21 +
create 14/14 still ALL PASS (existing suites now pump events for
the async probe; tar fixture ownership pinned to 0 for the
sandbox's nogroup), targeted compile, qmllint 0, offscreen load.
Still missing: 7z symlink targets not verified from the listing,
creating encrypted archives, tar extract ownership restore can
fail (exit 2, files written) when run as root on foreign-owned
entries.

Encrypted create (Dec 19, 2026, app-depth pass): Create gains a
Password-protect toggle with password + confirm fields (mismatch,
empty, and tar destinations disable Create with the reason named).
Zip encrypts contents with AES-256 via 7z (entry names stay
visible, as zip requires — the note under the form says so); 7z
also encrypts its headers, so even names need the password. The
password reaches 7z on stdin only ("-p" prompt), never argv,
logged or persisted; it is remembered for the session so the new
archive lists/extracts without re-asking, and forgotten if the
create fails or is cancelled. Tar + password and newline
passwords are refused by name, writing nothing. Verified:
tests/run-encrypt-create-test.sh 11/11 PASS over real 7z (create,
in-session list/extract, fresh-backend pause for both formats,
refusals, plain create unchanged).
Still missing: 7z symlink targets not verified from the listing,
tar extract ownership restore can fail as root (above).

7z symlink targets (Dec 19, 2026, app-depth chunk): the extract
probe now verifies every 7z symbolic link before writing. The
listing flags a link but not its target, so each target is read
from the entry itself (`7z e -so -spd`, wildcards off, `--` before
the name, stored password on stdin; encrypted archives pause for
the password first, then verify). Absolute/escaping targets refuse
the whole archive with the link and target named and nothing
written — previously 7z dropped such links mid-extract (exit 2)
after writing the other files. A target that leaves its own folder
with `..` (e.g. `sub/up -> ../a.txt`) is also refused up front,
because 7z itself drops those as dangerous; tar links resolve
against the link's folder, so the same target extracts from tar.
Duplicate link names and empty/over-long targets are refused as
unverifiable, as is a target read that fails or returns the wrong
byte count. Newer 7z builds that print `Symbolic Link =` /
`Hard Link =` in the listing are parsed and checked directly.
Verified: tests/run-sevenzip-link-test.sh 25/25 PASS over real
7z/tar fixtures (good/absolute/escaping/internal-`..` links,
wildcard/dash names, encrypted pause-then-refuse and
pause-then-extract, tar internal/escaping); conflict, create,
password, encrypt-create and probe suites still ALL PASS.
Still missing: tar extract ownership restore can fail as root
(above); a 7z link target like `../sub/file.txt` that 7z would
accept is refused by the stricter root-relative check.

Tar ownership (Dec 19, 2026, app-depth chunk B): tar extract
now passes `--no-same-owner`, closing the "ownership restore
can fail as root" gap. Extracted files and folders always
belong to the user extracting, never to the archive's recorded
uid/gid — as root, plain tar restored foreign ownership and
could exit 2 after writing the files when that owner could not
be chowned (the sandbox's nogroup gid); as a normal user this
was already tar's default, so only the root surprise is
removed, matching Archive Utility. Verified:
`tests/run-ownership-test.sh` 8/8 PASS (foreign-owned .tar and
.tar.gz fixtures extracted as root, stat-checked owner =
extractor, contents intact), conflict suite still ALL PASS,
targeted compile, offscreen smoke 5 s clean (no QML touched).
Still missing: a 7z link target like `../sub/file.txt` that 7z
would accept is refused by the stricter root-relative check;
archive permission bits (incl. setuid) are still restored as
recorded by the tools.

Setuid/setgid strip (Dec 19, 2026, app-depth chunk): extracted
items no longer keep setuid/setgid bits, closing the
"permission bits (incl. setuid) restored as recorded" gap for
the dangerous pair. Tar as root restores a 4755 tool and a
2755 folder exactly; after every extract job — success,
failure or cancel, since partial files remain — the backend
lstats the entries that job wrote (the probe's listing, minus
anything the user chose to skip, so their own pre-existing
files are never touched), chmods setuid/setgid off regular
files and folders only (links are never followed), and the
status reports "Setuid/setgid bits were removed from N
item(s)" or names the count it could not strip. Every other
bit is restored as recorded, sticky included. Verified:
`tests/run-special-bits-test.sh` 26/26 PASS over real
tar/zip/7z fixtures (tar 4755→755 and 2755→755 with the note,
plain exec and sticky preserved, zip/7z carry no special
bits, skipped pre-existing setuid file untouched), ownership
and conflict suites still ALL PASS, full app build against
`build/prefix` glass-ui, offscreen smoke 5 s clean (no QML
touched). Still missing: a 7z link target like
`../sub/file.txt` that 7z would accept is refused by the
stricter root-relative check; other permission bits (incl.
world-writable) are still restored as recorded; an implicit
parent folder the listing never named is created by the tool
with default mode and is not stripped (it carries no recorded
bits to strip).

7z link depth rule (Dec 19, 2026, app-depth chunk A): the
"../sub/file.txt refused by the stricter root-relative check"
gap closes. The probe now mirrors 7z's own two rules, measured
against 7z 23.01 over a target-shape matrix: containment
(resolved against the link's folder, it must stay inside the
destination — a depth-positive "../../x/y/z.txt" from a shallow
link still refuses) plus 7z's lexical depth rule (normal
components minus ".." must be positive, or 7z drops the link
mid-extract). So "../sub/file.txt" from "a/b/link" and
"../../../x/y/z/w.txt" from "a/b/c/link" extract as real
symlinks, while "../a.txt", "x/.." and "." — depth zero, dropped
by 7z even though they resolve inside — refuse up front with
nothing written. Tar and hard-link rules are unchanged.
Verified: `tests/run-sevenzip-link-test.sh` ALL PASS (deep
depth-positive links extracted and read through, dot link and
escaping depth-positive link refused, prior
absolute/escaping/internal-`..`/wildcard/encrypted/tar cases
unchanged). Still missing: other permission bits (incl.
world-writable) are still restored as recorded; an implicit
parent folder the listing never named is created by the tool
with default mode and is not stripped (it carries no recorded
bits to strip).

World-writable strip (Dec 19, 2026, app-depth chunk): the
setuid/setgid strip now also removes world-writable
(other-write) from extracted regular files and folders — an
archive carrying 0666/0777 entries no longer leaves files any
local account can modify. Same rules as the special-bits
strip: only entries the job wrote (success, failure or
cancel), links never followed, skipped pre-existing files
untouched, and the status reports the count separately
("World-writable permission was removed from N item(s)").
Group-writable, sticky and exec bits are still restored as
recorded (0666 -> 664, 01777 -> 01775). Harness:
tests/run-special-bits-test.sh extended (0666 file, 0777 and
01777 folders, group-writable preserved, skipped
setuid+world-writable file untouched). Still missing: an
implicit parent folder the listing never named is created by
the tool with default mode and is not stripped (it carries no
recorded bits to strip).

Implicit parent strip (Dec 19, 2026, app-depth chunk): the
"implicit parent folder … is not stripped" gap closes. Before
an extract job starts, the backend records ancestor folders of
written entries that the listing never names and that do not
exist yet; the tool creates them with its default mode (0777
under a zero umask), and the post-extract strip now removes
setuid/setgid/world-writable from those created folders too
(success, failure or cancel, like listed entries), reporting
"That includes N folder(s) the archive did not list, created
during extraction." A parent that already existed — including
a skipped conflict — is the user's own folder and is never
touched, explicit folder entries keep their existing strip,
and an implicit path that is not a real folder afterwards
(link, file) is left alone. Verified:
tests/run-special-bits-test.sh extended, 47/47 PASS (tar and
zip fixtures listing only deep/nested/file.txt under umask 0:
both implicit parents 777 -> 775 with the status note;
pre-existing 777 parent untouched while the created nested
parent is stripped; prior setuid/world-writable/skip cases
unchanged). Still missing: nothing from the permission-strip
line — group-writable, sticky and exec bits are still restored
as recorded, by design.

tar.zst (Dec 19, 2026, app-depth chunk): .tar.zst/.tzst are
recognised archives; list/extract/verify ride tar's
auto-detection, create uses the --zstd filter (a tar built
without zstd fails the job with tar's own error). The format
picker in QML does not offer it yet — typing the extension
works. Verified: tests/run-create-test.sh (tar.zst in the
same-folder format matrix + isArchivePath checks).

tar.lz4/lzma (Dec 19, 2026, app-depth chunk): .tar.lz4/.tlz4
and .tar.lzma are recognised archives (isArchivePath,
formatOf); list/extract/verify ride tar auto-detection,
create uses the --lz4/--lzma filters like --zstd, and the
unknown-extension message names them. Packaging depends now
include zstd + lz4 (lzma rides xz) so the filters exist on
the installed system. The format picker in QML does not
offer them yet — typing the extension works. Verified:
tests/run-create-test.sh ALL PASS (tar.lzma in the
same-folder format matrix with relative entries, lz4/lzma
recognition, unknown-extension message); the sandbox has
no lz4 program, so tar.lz4 create is proven only to fail
honestly with nothing half-written kept — the round-trip
case in the harness runs where lz4 is installed.

Format picker (Dec 19, 2026, app-depth chunk): the picker gap
closes — every format create() accepts is now pickable: Zip,
Tar.zst, Tar.lz4, Tar.gz, Tar.xz, Tar.bz2, Tar.lzma, Tar, 7z
(tar.bz2 and plain tar were missing too). The list is
backend-owned (Arc.createFormats(), with a one-line detail
per format shown under the picker) so QML cannot drift from
create() again; Arc.createExtensions() (longest-first, .tgz/
.tzst/.tlz4 aliases) makes format switching strip a typed
suffix instead of stacking ".tar.zst.zip", typing an
extension by hand moves the picker to match, the drop-zone
text names the tar filters, and the desktop entry declares
the zstd/lz4/lzma mimes. Verified: tests/run-create-test.sh
ALL PASS incl. the picker contract (every creatable format
offered + labelled, extensions longest-first, no .rar),
syntax-only compile of backend.cpp, qmllint no syntax errors
(unresolved-singleton warnings pre-existing; /tmp was full so
no full app build this chunk). Still missing: nothing from
the picker line; tar.lz4 create still needs the lz4 program
installed (packaging depends on it; without it the job fails
with tar's own error and keeps nothing).

Extract Selected (Dec 19, 2026, app-depth chunk): one listed
item extracts on its own — Extract Selected button or
double-click a row; a folder entry brings its whole subtree.
It rides the same async probe / conflict pause / password
pause / special-bits strip as whole-archive extract, scoped to
the entries that would be written: an unsafe sibling elsewhere
in the archive neither blocks a clean item nor is written,
selecting the unsafe entry itself refuses, a sibling conflict
does not pause, and the password retry remembers the selection
(it never widens into a whole-archive extract). Member names
reach the tool literally — unzip patterns escaped (wildcards
and a leading dash), tar --no-wildcards naming only the
selected entry (a folder member streams its subtree;
descendants named too would read "not found" on a compressed
stream), 7z -spd with "--" — so "a*b.txt" and "-dash.txt"
extract as themselves. A name not in the archive refuses
exactly. Verified: tests/run-extract-entry-test.sh ALL PASS
(32 checks over real zip/tar.gz/7z: single file, folder
subtree, wildcard/dash names, missing entry, scoped conflict
pause + skip, unsafe sibling vs unsafe selection, encrypted
7z password retry extracting only the selection);
run-conflict-test.sh and run-password-test.sh still ALL PASS;
qmllint no syntax errors (unresolved-module warnings
pre-existing). Still missing: multi-select extract (one item
at a time), and a zip containing any symlink still refuses
even a clean selected item (zip listings hide link targets,
so the scan cannot scope itself); tar.lz4 create still needs
the lz4 program installed.

Multi-select extract (Dec 19, 2026, app-depth chunk): the
"multi-select extract (one item at a time)" gap closes.
Command/Control-click toggles rows, Shift-click and
Shift+arrows extend a range from the anchor, Command/Control+A
(or Edit > Select All) selects everything shown, and Extract
Selected becomes "Extract N Selected". Filtering drops picks
it hides, so nothing extracts unseen; double-click still
extracts that one item. Backend extractEntries() rides the
same async probe / conflict pause / password pause /
special-bits strip scoped to the union of the selection
(folder picks bring subtrees, overlapping picks write each
entry once, duplicates dedupe): an unsafe selected entry
refuses the whole selection naming it and writes none of the
clean picks, an unsafe unselected sibling neither blocks nor
is written, one missing name refuses all naming it, conflicts
pause on selected items only, and the password retry
(wrong password included) remembers the full selection.
Member names stay literal per tool (unzip patterns escaped,
tar --no-wildcards naming only the minimal selected roots so
a folder+child pick cannot read "not found" on a compressed
stream, 7z -spd with "--"). Verified:
tests/run-extract-entry-test.sh ALL PASS (56 checks: prior 32
plus multi/overlap/missing/conflict per zip/tar.gz/7z, empty
selection, unsafe pick vs clean selection, encrypted
multi-selection password retry); run-conflict-test.sh and
run-password-test.sh still ALL PASS; qmllint no syntax errors
(unresolved-module warnings pre-existing). Still missing: a
zip containing any symlink still refuses even a clean
selection (zip listings hide link targets, so the scan cannot
scope itself); tar.lz4 create still needs the lz4 program
installed.

Link-entry pre-check + permission sweep (Dec 19, 2026,
security round, the Files b9caac54 rules): the write-through
check compared raw stored names, so "./a/evil", "a/./evil" and
"a//evil" all wrote through a link entry "a" (and "a/evil"
through a link stored as "./a") into its target folder,
bypassing the conflict check's naming too; it now compares
normalised paths. Special entries refuse in every format
(tar socket/'?' and 7z Attributes c/b/p/s joined device/fifo;
the zip typed listing refuses c/b/p/s as well as links, is
scoped to the entries being extracted -- a clean selected
item now extracts past an unselected zip link, closing that
gap -- and a failed/timed-out zip link listing refuses as
unverifiable instead of proceeding). A pre-existing symlink
where an entry's parent folder must go (or at a folder
entry's own name) refuses instead of writing through it; a
plain-file ancestor stays a Skip-able conflict. A dangling
symlink at the new-folder destination name counts as taken,
and a destination planted during the probe/conflict pause is
skipped over for the next free suffix. Tar extracts with
--no-same-permissions beside --no-same-owner, and the
post-extract sweep strips setuid/setgid/sticky (07000) plus
other-write and removes a special item that lands despite
the probe. Safe internal links still extract. Verified:
tests/run-link-entry-test.sh 13/13 PASS (four write-through
spellings refused with nothing written, safe link, tar/zip
specials, zip link whole-refuse vs selected-extract,
ancestor symlink with outside untouched, dangling-symlink
destination, setuid/world-writable at umask 0);
run-special-bits-test.sh tar/zip PASS (49 checks, only the
3 a.7z checks fail -- no 7z binary in the sandbox);
run-conflict-test.sh PASS except the 7z fixture;
ownership/probe/create suites ALL PASS; security-guards A1
checks pass. NOT live-verified: 7z special-attribute listing
shape on Arch (no 7z here; attrsTypeChar mirrors the
documented mode token).
