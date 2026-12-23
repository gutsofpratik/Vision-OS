# glass-music — Music (APPS B1 deepening, 2026-12-18)

macOS-first local library on `glass-ui`: unified toolbar + traffic
lights, 13px density, hairlines, blue ON, dark + light via Theme,
original drawn icons and generated-gradient artwork (deterministic per
album; no borrowed artwork). GlassWindow root.

Real function, nothing seeded (Radio streams real public stations, below):
- Sidebar: Songs / Albums (grid) / Artists / Favourites / Recently
  Added, plus Playlists (create/delete, add/remove tracks, persisted
  JSON in the app data dir; right-click a playlist to delete it).
- Track table: Title/Artist/Album/Format/Size, search across all
  three, favourite hearts, right-click menu (Play, Add to Up Next,
  Favourite, Add to <playlist>, Remove from Playlist, Show in Folder).
- Up Next queue panel: add, remove, clear; Next plays the queue first.
- Now-playing bar: artwork, title/artist/album, prev/play-pause/next,
  shuffle, repeat-one, seek bar with elapsed/remaining, volume +
  mute (persisted), favourite, queue toggle.
- Lyrics (button / Ctrl+L): sidecar `.lrc` or embedded tags (below),
  synced lines highlight + auto-scroll with a Follow toggle, click a
  synced line to seek.

Playback is real and in-app via QtMultimedia (`QMediaPlayer` +
`QAudioOutput` in the backend, Arch `qt6-multimedia`): Up Next queue
plays before the view the track was started from, end-of-track
advances (stopping at the end of the context; manual Next wraps),
Previous restarts after 3 s then walks play history, and embedded
title/artist/album tags are read at scan time for every library row
(filename/folder fallback per field; see the tail entry), with the
player-reported tags still winning for the playing track when
present (the Time column shows the real duration for the playing
track, —:— elsewhere). The
backend publishes MPRIS (`org.mpris.MediaPlayer2.glassmusic`, root +
Player interfaces, PropertiesChanged/Seeked), so the shell's Control
Centre Now Playing sees and drives it; no session bus simply leaves
it unpublished. Honest failures, stated in the bar: no audio output
device or an undecodable file reports the error and does not fake a
playing state — right-click → Open in Default Player is the explicit
fallback.

Build order: `glass-ui` first, then this package.

Team 4 pass (2026-12-18): Search row focuses the search capsule and
typing jumps to Songs; Home "Recently Added" is now truly newest
albums; sortable Title/Artist/Album/Format/Size headers plus an
honest Time column (—:—, no duration without QtMultimedia);
playlist rename; Previous walks real play history; shuffle never
repeats the current track; Up/Down/Space/Ctrl+F keyboard; cached
track/album/artist derivations, view fade + queue fade, album hover
lift. Filename parsing strips track numbers and uses the
Artist/Album folder layout. (Superseded below: in-app playback/duration/volume/tags landed with
QtMultimedia; mini player remains. Lyrics and genres/composers
landed later, below.)
Finisher audit (2026-12-18): keyboard shortcuts no longer fire while
typing in search/playlist sheets; artwork glyph renders at size
(not scaled/blurry); dead code removed. Compile + qmllint 0 +
dark/light screenshots in iso/screenshots/apps8/team4/.
Team 3 audit (2026-12-18): favourites/playlists saves are atomic
(QSaveFile, write+commit checked); 5,000-track cap now says so in
the error line instead of silently truncating; empty/duplicate
favourite paths dropped on load; minimum window 900x600.
Team 5 polish (2026-12-18): player is a centred floating pill (max
880px, shadow, centre column shrinks before groups collide; lyrics/
volume glyphs hide when narrow); queue panel slides and main area
reflows smoothly; hero shorter with hairline/specular; track-table
flex columns share leftover width (no overflow at minimum window),
hover actions fade and Size yields to them; search clear button;
album hover lift; All Playlists rows right-aligned counts + context
menu. Sub-dialogs only where mac grammar asks: playlist delete now
confirms (destructive), create/rename sheets focus the field, disable
the primary when empty/unchanged, reserved error line. Still missing: mini player. (Lyrics and genres/composers landed
later, below.)

QtMultimedia wiring (2026-12-18): backend-owned QMediaPlayer/
QAudioOutput transport (queue/context/shuffle/repeat-one/history/
seek/volume/mute persisted via QSettings), embedded-tag override for
the playing track, MPRIS publisher in src/mpris.{h,cpp} (DBus +
Multimedia in CMake, qt6-multimedia in the PKGBUILD). Code-only pass
— not yet compile/run-verified; needs the Arch build + a real audio
device, and a Control Centre check that the shell picks the player up.

Lyrics (Dec 18, 2026): the dead "Lyrics aren't available" button is
real. Sources, all local, nothing fetched: a sidecar `.lrc` beside
the track (`<name>.lrc`, `<name>.LRC` or `<file>.lrc`), or embedded
tags read by a dependency-free QtCore parser (`src/lyrics.*`, since
QtMultimedia has no lyrics metadata key) — ID3v2 USLT/SYLT
(v2.2/2.3/2.4, all text encodings, sniffed by magic so tagged AAC
works), FLAC Vorbis `LYRICS`/`UNSYNCEDLYRICS`, MP4/M4A `©lyr`
(UTF-8/UTF-16, moov anywhere). LRC support: timestamps (tenths/
centis/millis), repeated-line stamps, `[offset:]`, metadata tags,
enhanced `<mm:ss.xx>` word tags stripped; embedded values carrying
LRC timestamps are synced too. Precedence: synced beats unsynced,
sidecar beats embedded between equals. Panel shares the Up Next
slot (opening one closes the other): synced highlight follows
playback position, Follow toggle, click-to-seek, source stated in
the header ("Synced · song.lrc" / "Embedded in the file"), honest
empty state with the `.lrc` hint; reopening the panel re-reads, so
a sidecar added mid-playback appears. Harness:
`tests/run-lyrics-test.sh` (79 checks, crafted ID3/FLAC/MP4/LRC +
corrupt fixtures). Verified here: harness 79/79, backend+lyrics
syntax-compile against stub QtMultimedia headers (no
qt6-multimedia in this sandbox), qmllint with only the pre-existing
unqualified-`Music` warnings (module not built locally). Still
needs the Arch build + a real track with lyrics to verify live.
Honest gaps: OGG/Opus embedded comments and WAV `LIST` lyrics are
not read (sidecar `.lrc` works for those files), SYLT in
MPEG-frame timestamps is skipped (USLT fallback), no lyrics
editing or online lookup.

Genres + Composers (Dec 19, 2026, app-depth chunk): the last named
library gap. Genre/composer are read from each file's embedded tags
at scan time by a dependency-free QtCore parser (`src/tracktags.*`,
same pattern as lyrics; QtMultimedia only reports the playing
track's tags): ID3v2 TCON/TCOM (v2.2 TCO/TCM, all encodings,
multi-value, ID3v1 numeric refs "(17)"/refinements/"(RX)"/"(CR)",
unsynchronised tags, compressed frames skipped honestly), ID3v1
trailer genre fallback, FLAC Vorbis GENRE/COMPOSER (repeated
entries), MP4 ©gen / gnre index / ©wrt (custom ©gen beats gnre).
Seek-based walking — cover art and audio are never read, only the
wanted frame/box bodies (capped), corrupt tags yield nothing.
Sidebar Genres/Composers rows with counts (macOS Library order),
grouped list like Artists (albums · tracks), click filters Songs;
a track with two genres counts in both, casing variants merge,
untagged tracks stay out and the empty state says tags are the
source. Search now matches genre/composer too. Harness:
`tests/run-tracktags-test.sh` (55 checks, crafted ID3/FLAC/MP4 +
corrupt fixtures; lyrics suite still 79/79). Verified here:
harness 55/55, backend+tracktags syntax-compile against stub
QtMultimedia headers (still no qt6-multimedia in this sandbox —
cmake configure fails on that pre-existing missing package, not
this change), qmllint warning count 76 vs 75 at HEAD, the +1 being
the same pre-existing unqualified-`Music` class (GlassMusic module
not built locally). Still needs the Arch build + a tagged library
to verify live. Honest gaps: OGG/Opus embedded comments and WAV
LIST chunks are not read (same gap as lyrics), no tag editing,
title/artist/album still come from filename/folder except for the
playing track, mini player still missing.

Captions preference (Dec 19, 2026): Settings > Accessibility >
Captions > Prefer closed captions and subtitles is enforced
here -- with the row on, a track that has lyrics (sidecar .lrc
or embedded) opens the lyrics panel by itself; closing it by
hand sticks for that track, and turning the row on mid-track
opens it live (shared a11y/* pref, watched). Tracks without
lyrics open nothing and invent nothing.

Ogg/Opus + WAV tags (Dec 19, 2026, app-depth chunk): the twice-
labelled "OGG/Opus embedded comments and WAV LIST chunks are not
read" gap is closed for both lyrics and genre/composer. Ogg pages
are walked and packets reassembled (a comment packet with cover art
or long lyrics spans pages; 255-byte segments continue it), first
logical stream only, comment packet second or the search ends:
Vorbis (\x03vorbis) and Opus (OpusTags) comments feed the same
Vorbis-comment parser as FLAC, so LYRICS/UNSYNCEDLYRICS (LRC values
sync) and repeated GENRE/COMPOSER work identically. WAV
(RIFF/RIFX/RF64, ds64 data size honoured, chunks seek-walked so
tags after the audio are found): lyrics from an embedded ID3 "id3 "
chunk with LIST INFO ILYR as fallback (ICMT comments are never
shown as lyrics); genre/composer from the ID3 chunk with INFO
IGNR / ICOM / IMUS filling whichever field it lacks. Harnesses:
tests/run-lyrics-test.sh 91/91 (was 79), tests/run-tracktags-
test.sh 73/73 — multi-page comment packets, Opus, Speex unread,
odd-size data pad, RF64/RIFX, corrupt page/chunk fixtures.
Still missing: FLAC-in-Ogg and Speex comments, tag editing,
title/artist/album still filename/folder except the playing track,
mini player.

Mini player + playback speed (Dec 19, 2026, app-depth chunk):
Mini Player (toolbar / player-bar button / Ctrl+Shift+M, Esc or
expand returns to the exact previous size) shrinks the same window
to artwork + transport — library, queue and selection untouched,
queue/lyrics panels close on entry and stay out. Playback speed
gets a real control: a 1× button in the player bar opens a
checkmarked ladder (0.5/0.75/1/1.25/1.5/2×, src/playbackrate.h);
the backend snaps any value (stored settings, MPRIS Rate) onto the
ladder, persists it, and reapplies it on every track start.
Harness: tests/run-playbackrate-test.sh (26 checks). Still
missing: tag editing, title/artist/album tags for library rows,
FLAC-in-Ogg/Speex comments; mini player is same-window (no
always-on-top claim on Wayland).

Library title/artist/album tags (Dec 19, 2026, app-depth chunk):
the labelled "title/artist/album still filename/folder except the
playing track" gap is closed. The existing scan-time parser
(src/tracktags.*, already walking every file for genre/composer)
now also reads identity in the same single seek-based pass — no
second file pass, audio/cover art still never read: ID3v2
TIT2/TPE1/TPE2/TALB (v2.2 TT2/TP1/TP2/TAL, all encodings,
multi-artist NUL values joined, first title/album wins), ID3v1
trailer title/artist/album filling fields v2 left empty, Vorbis
TITLE/ARTIST/ALBUMARTIST (incl. "ALBUM ARTIST")/ALBUM in FLAC and
Ogg Vorbis/Opus comments, MP4 ©nam/©ART/aART/©alb, WAV ID3 chunk
with LIST INFO INAM/IART/IPRD (IALB only when IPRD absent) filling
gaps. Each field falls back on its own (TrackTags::resolveDisplay):
a title-only tag keeps the filename artist and folder album,
whitespace-only/corrupt/compressed values count as absent, and
artist is the tagged artist(s), else the album artist(s) (real tag
data on compilations carrying only TPE2/ALBUMARTIST/aART), else the
filename/folder guess with honest "Unknown Artist". Rows, Albums,
Artists, search, sort, queue, now-playing fallback and MPRIS
metadata all consume the same row facts, so they pick the tags up
with no QML behaviour change (header comment only). Large
libraries: the first scan is still the existing synchronous capped
(5,000) pass, now with tags cached by path+size+mtime and pruned
to the scanned set, so rescans and favourite toggles re-open only
changed files instead of re-reading every tag. Harness:
tests/run-tracktags-test.sh 164/164 (was 73; identity per format,
precedence, partial/blank/corrupt fallback); lyrics 91/91 and
playback-rate 26/26 unchanged; backend+tracktags syntax-compile
against stub QtMultimedia headers (still no qt6-multimedia in this
sandbox, qmllint not on PATH — QML change is comment-only). Still
needs the Arch build + a real tagged library to verify live.
Honest gaps: first scan remains synchronous (no async scan yet),
FLAC-in-Ogg/Speex comments unread (those rows keep filename/folder
identity), no tag editing, no album-artist grouping (Albums still
group by album name, "Various Artists" when artists differ), and
values are whitespace-collapsed/capped at 200 chars like
genre/composer.

Album-artist grouping (Dec 19, 2026, app-depth chunk): the
labelled "no album-artist grouping" gap is closed. An album is
now its name PLUS its album artist (src/albumgroup.h, grouped
through the backend's albumGroupKey bridge so QML and the
harness share one definition): two artists' "Greatest Hits"
are two cards, and a compilation whose tracks differ but share
one album artist (TPE2 / ALBUMARTIST / aART, e.g. "Various
Artists") is one card naming that artist -- the old guessed
"Various Artists" from differing track artists is gone. Rows
carry albumArtist (tagged album artist, else the resolved
artist, so untagged albums group by artist exactly as before);
opening an album filters by name and album artist; Artists/
Genres/Composers album counts count grouped albums; search
matches album artist too. Verified: tests/run-albumgroup-
test.sh 6/6, tests/run-tracktags-test.sh 168/168 (albumArtist
resolution), backend syntax-compile against stub QtMultimedia
headers (still no qt6-multimedia in this sandbox), qmllint
warning count +1 vs HEAD, the same pre-existing unqualified-
`Music` class. Still needs the Arch build + a tagged library
(compilation + same-named albums) to verify live. Honest gaps:
an untagged compilation (no album-artist tag, differing track
artists) still splits per artist -- nothing in the files says
it is one album; first scan remains synchronous; no tag
editing; FLAC-in-Ogg/Speex comments unread.

FLAC-in-Ogg + Speex comments (Dec 19, 2026, app-depth chunk): the
repeatedly labelled "FLAC-in-Ogg/Speex comments unread" gap is
closed for both identity tags and lyrics. The Ogg packet walker
(src/tracktags.*, src/lyrics.*) now recognises the FLAC-in-Ogg
identification packet (0x7F "FLAC", version, big-endian header
count), rebuilds the native FLAC metadata stream from the header
packets and reads its Vorbis-comment block; a declared count of 0
scans at most 64 packets and stops at the last metadata block, so
audio frames are never read as tags. Speex's second packet is the
comment body verbatim. The library scan also picks up *.oga and
*.spx. Verified: tests/run-tracktags-test.sh 185/185 (was 168;
multi-block FLAC-in-Ogg, zero header count, no-comment impostor
audio packet, Speex identity) and tests/run-lyrics-test.sh 94/94
(synced FLAC-in-Ogg lyrics, Speex lyrics, header-only Speex
honestly empty). Still missing: first scan remains synchronous
(no async scan yet), no tag editing.

Asynchronous library scan (Dec 19, 2026, app-depth chunk): the
repeatedly labelled "first scan remains synchronous (no async
scan yet)" gap is closed. The scan itself moved verbatim into a
QtCore-only core (`src/libraryscan.*`: same extensions, same
5,000 cap and wording, same tagged identity/genre/composer with
per-field filename/folder fallback, same sorting, same
path+size+mtime tag cache), and the backend runs it on a worker
thread (QThread + QPointer + generation, the house pattern), so
the window is usable immediately and stays responsive through
the first scan and every rescan. The library already on screen
stays up while a rescan runs; results publish atomically on
completion, never row by row, so Albums/Artists/search/grouping
never churn mid-scan. Progress is honest: the sidebar shows a
running "Scanning… N songs" count with a cancel button (spin
respects Reduce Motion) -- no percentage, because the total is
unknowable until the walk ends. Cancel stops at the next file
and keeps the previous library exactly as it was; a cancelled
first scan leaves an honest "Library not scanned yet" state
(`libraryLoaded`) instead of pretending the folder is empty, and
the Home hero and empty states say scanning / not-scanned /
genuinely empty as three different things. Rescan during a scan
cancels and restarts it (toolbar reads "Restart Scan"); the tag
cache travels to the worker by value and back -- pruned to the
scanned set on completion as before, merged-but-unpruned after a
cancel so cancelling never evicts the unscanned remainder's
tags. A heart toggle no longer triggers a rescan at all: it
flips the row in place, and a toggle made mid-scan is re-applied
over the worker's snapshot at publish, so it is never
overwritten. Lyrics and playback are untouched. Verified:
`tests/run-libraryscan-test.sh` 49/49 (tagged identity/fallback
preservation, favourite snapshot, sorting, cap + exact-cap,
cache hit/stale/prune, cancel before the first file and
mid-scan via progress, progress cadence 25/50/final, empty and
missing folders, clean worker-thread run); existing suites
unchanged (tracktags 185/185, lyrics 94/94, albumgroup 6/6,
playbackrate 26/26); backend + libraryscan + lyrics + tracktags
+ mpris syntax-compile warning-free against stub QtMultimedia
headers (still no qt6-multimedia in this sandbox -- cmake
configure fails on that pre-existing missing package only), and
a scratch event-loop run of the real backend against those
stubs over a 4,000-file library passed 15/15 (scanning state,
cancel first scan with no partial publish, rescan to 4,000
rows, mid-scan heart surviving publish, restart-pending);
qmllint with the GlassUI import path: 88 warnings vs 81 at HEAD,
the +7 all the same pre-existing unqualified-`Music` class
(GlassMusic module not built locally), no new warning kinds.
Still needs the Arch build + a real large library to verify
live (window responsiveness and cancel feel, scan row in
dark/light). Honest gaps: no progress percentage (by design,
above), results are not published row-by-row during the scan,
tag reads stay serial on the one worker thread, there is still
no filesystem watcher/auto-rescan when files change on disk,
and tag editing is still missing.

In-place retag auto-rescan + icon semantics (Dec 19, 2026,
app-depth chunk): the labelled "retagging a file in place still
needs the manual Rescan" gap is closed for covered tracks.
Directory watches already caught arrivals/departures/renames;
now per-file QFileSystemWatcher watches on the scanned tracks
(src/librarywatch.h fileWatchSet: audio only, sorted/deduped,
capped at 2,048 files on top of the 1,024-directory cap) catch
a same-name rewrite, debounced into the same rescan -- and the
size+mtime tag cache means only the changed file is re-read.
Atomic-replace saves drop the file watch, so the backend
re-adds it on the change event and at every watch refresh (the
directory watch sees the replace either way). Beyond either cap
watchTruncated flips and the sidebar already reads "Watching
part of Music folder" -- those tracks still need Rescan for an
in-place edit, stated rather than hidden. Icon audit fixes in
the same pass: Radio/Store empty states used clock/star and now
use the real radio/store glyphs; the Artists sidebar kind was
named "mic" while drawing a person, renamed "artist". Verified:
tests/librarywatch-test.cpp 29/29 (file-set audio-only/sorted/
deduped, cap/exact/zero/negative) run against a minimal QString
shim in /tmp -- this sandbox currently has no Qt6 dev files at
all (pkg-config Qt6Core missing), so the official runner,
backend compile and qmllint could not run here and are owed on
the Arch build, along with a live retag-while-open check.
Still missing: tag editing itself (this only notices edits made
elsewhere).
Polish pass (Dec 19, 2026, team 2): Vision naming in UI (Store,
Vision Account, Music; no Glass names), empty-state glyphs match
their views (radio/store/heart/users), sort indicator is a drawn
chevron, disabled transport desaturates, row/artwork radii on the
canonical set, lyrics instrumental marker is words, now-bar shadow
inset so it never reads as a second border.


Tag editing itself (Dec 19, 2026, app-depth chunk): the last
labelled library gap is closed. Right-click a track, Edit
Tags: the sheet shows the file's embedded title / artist /
album artist / album / genre / composer -- never the filename/
folder fallback, so saving cannot bake a guess into the file
-- multi-values separated by ";", clearing a field removes
that tag, Save enables only on a real change, and a successful
save rescans so the row, Albums, Artists, Genres and
Composers pick the new tags up. The writer (src/tageditor.*,
QtCore-only, magic-sniffed like the reader) is deliberately
conservative: ID3v2.2/2.3/2.4 rewrites preserve every
non-edited frame byte-for-byte (cover art, lyrics, TXXX),
write edited frames in the tag's own version/encoding,
de-stuff unsynchronised tags, drop the extended header/footer
whose checksums would go stale, keep the audio offset when
the new tag fits the old space, and sync an ID3v1 trailer so
cleared fields are not refilled from it (inspect gap-fills
from the trailer exactly like the reader); an untagged MPEG
file gets a new ID3v2.4 tag; native FLAC rewrites the
Vorbis-comment block (inserted after STREAMINFO when absent)
preserving vendor, unknown entries (LYRICS/DATE/pictures) and
every other metadata block, normalising ALBUM_ARTIST variants
to ALBUMARTIST. Writes are atomic (QSaveFile rename,
permissions carried over, symlinks edit their target), refuse
when the file changed on disk since the sheet opened
(size+mtime guard), refuse overlong/over-numerous values the
reader would truncate, and re-read the file after committing
-- success means the tags on disk are the tags asked for.
The playing track refuses (stop it first). MP4/M4A, Ogg/Opus/
Speex/FLAC-in-Ogg and WAV tags stay read-only, and the sheet
opens with that reason stated and Save disabled instead of
pretending; corrupt tags and compressed/encrypted edited
frames likewise refuse rather than drop data. Verified:
tests/run-tageditor-test.sh 62/62 (crafted ID3v2.2/2.3/2.4 +
FLAC fixtures: preservation, clearing, growth, unsync,
trailer sync, new tag, refusals, changed-on-disk, symlink,
permissions), tracktags reader suite unchanged 185/185,
backend syntax-compile warning-free against stub QtMultimedia
headers (no qt6-multimedia in this sandbox), qmllint 92
warnings vs 90 at HEAD, the +2 the same pre-existing
unqualified-`Music` class. Still needs the Arch build + a real
library to verify live (sheet in dark/light, a retag landing
in Albums/Artists, playback of a retagged file). Honest gaps:
MP4/Ogg/WAV writing, lyrics/cover-art/date/track-number
editing (preserved, not editable), batch editing, and APE
tags are neither read nor written (an APE-tagged MP3 may show
the APE values in other players).

WAV tag writing (Dec 19, 2026, app-depth chunk): plain
RIFF/WAVE files are writable — the "id3 " chunk is rewritten
with the same ID3 rules (inserted before "data" when absent),
LIST INFO INAM/IART/IPRD sync so cleared fields do not refill
from INFO, unknown INFO entries and every other chunk are
preserved byte-for-byte, RIFF size recomputed. RIFX/RF64
refuse with the reason. Verified:
tests/run-tageditor-test.sh ALL PASS (WAV inspect/write/clear/
untagged-insert + RIFX refusal). Honest gaps: MP4/Ogg
writing, lyrics/cover-art/date/track-number editing, batch
editing, APE tags.

Ogg Vorbis/Opus tag writing (Dec 19, 2026, app-depth chunk):
the "MP4/Ogg writing" gap is closed for Ogg. The comment
packet (packet 2, \x03vorbis / OpusTags; inserted before the
setup/audio packet when absent, like the FLAC block) is
rewritten with the same vendor/unknown-entry preservation as
FLAC (LYRICS/DATE/TRACKNUMBER/encoder survive, ALBUM_ARTIST
variants normalise to ALBUMARTIST), plus the Vorbis framing
byte and any OpusTags trailing padding. Only the pages the
comment packet touches are rebuilt — granule 0, correct Ogg
page CRCs, segments sharing those pages with neighbouring
packets kept byte-for-byte (a real libvorbis file packs
comment + setup header on one page; the setup segments ride
on the rebuilt comment page when they fit, so the audio
pages stay byte-identical) — and every other page is copied
byte-for-byte, with only sequence number + CRC patched when
the comment grows or shrinks across a page boundary. Audio/
setup packets and all granule positions are preserved,
continued packets included. The whole stream is validated
before anything is written, so chained/multiplexed streams
(more than one serial, a second BOS, pages after EOS),
FLAC-in-Ogg, Speex and other codecs, corrupt pages (bad CRC,
broken page sequence, continued-flag mismatch, corrupt
comment packet) and truncated files (no EOS, incomplete
final packet, page past EOF) refuse with the reason stated
in the sheet instead of being rewritten on a guess; inspect
reports the same refusals, so Save is never offered for a
file the writer would reject. Verified:
tests/run-tageditor-test.sh 123/123 (was 68; crafted Vorbis/
Opus fixtures with an independent page parser — preservation,
clearing, growth and shrink across page boundaries, comment
insertion, 255-boundary terminating segment, continued audio
packet, 12 refusal fixtures), plus real libvorbis/libopus
files retagged here: ffprobe shows the new fields with
encoder/comment entries preserved, ffmpeg decodes both
cleanly, and packet comparison proves id/setup/audio packets
byte-for-byte with granules unchanged. Still needs the Arch
build + a real library to verify live (sheet in dark/light,
a retagged .ogg/.opus landing in Albums/Artists, playback).
Honest gaps: MP4/M4A writing is still read-only (the last
format), FLAC-in-Ogg/Speex tags stay read-only, chained/
multiplexed Ogg files are refused rather than edited,
lyrics/cover-art/date/track-number editing (preserved, not
editable), batch editing, and APE tags are neither read nor
written.

MP4/M4A tag writing (Dec 19, 2026, app-depth chunk): the
last read-only format is writable. moov/udta/meta/ilst items
©nam/©ART/aART/©alb/©gen/©wrt are rewritten (one UTF-8 data
atom per value, non-data children of an edited item kept,
duplicate items collapsed), gnre is synced into ©gen so a
cleared genre cannot refill from the index, and everything
else -- covr, ©lyr, trkn, ©day, ---- custom items, other
meta/udta/moov children, ftyp/free/mdat -- is copied
byte-for-byte; a missing udta/meta/ilst chain is created
(meta with an mdir hdlr). stco/co64 chunk offsets at/after
the old moov end shift by exactly the moov size delta
(moov-first/faststart files included), entries before moov
are untouched, and an entry pointing inside moov or past EOF
refuses as corrupt. Fragmented files (moof/mvex/sidx/mfra),
encrypted files (pssh, sinf/schm, enca/encv/encs sample
entries), external-media references (non-self-contained
dref), more than one moov/ilst, an ilst off the udta/meta
path, non-tiling boxes and malformed edited atoms all
refuse with the reason in the sheet; moov is rebuilt in
memory (64 MB cap), mdat only stream-copied. Verified:
tests/run-tageditor-test.sh ALL PASS (MP4 inspect/write/
clear, preservation, gnre sync, moov-first growth/shrink
stco, co64 + largesize/size-0 mdat, chain creation,
meta-under-moov, duplicate/UTF-16/Latin-1 inspect, 13
refusal fixtures, each leaving the file untouched), plus
real ffmpeg-written .m4a files (plain and +faststart)
retagged here: ffprobe shows the new fields with
date/comment/track/encoder preserved and ffmpeg decodes
both cleanly. Reader suites unchanged (tracktags 185/185,
lyrics 94/94). Still needs the Arch build + a real library
to verify live (sheet in dark/light, a retagged .m4a
landing in Albums/Artists, playback). Honest gaps:
FLAC-in-Ogg/Speex tags stay read-only, chained/multiplexed
Ogg and fragmented/encrypted MP4 are refused rather than
edited, lyrics/cover-art/date/track-number editing
(preserved, not editable), batch editing, and APE tags are
neither read nor written.

Batch tag editing (Dec 19, 2026, app-depth chunk): the
"batch editing" gap closes. Ctrl/Cmd+click multi-selects
tracks (Shift+click for a range, plain click collapses);
right-clicking inside the set offers "Edit Tags for N
Tracks…". The batch sheet prefills each field with the value
every editable track agrees on ("Mixed — type to replace
all" where they differ, never one track's value shown as
everyone's) and writes only fields ticked Apply -- unticked
fields keep each file's own embedded values, a ticked-empty
field clears that tag everywhere, and nothing is ticked by
default so opening + saving cannot rewrite a library by
accident. Semantics live in src/batchtags.* on top of the
single-file TagEditor (same formats, preservation and
atomic verified writes): every file is judged on its own --
unsupported/corrupt formats, read-only files (no write
permission bit, respected even if the process could force
it), the track loaded in the player and duplicates are
refused/skipped per file with the reason stated while the
rest still save; a file already matching the patch is
"unchanged" and not rewritten (mtime untouched). The sheet
shows the per-file report (updated/unchanged/refused/
skipped + verbatim reasons) instead of a blanket done, and
the library rescans when anything updated. Verified:
tests/run-batchtags-test.sh BATCHTAGS TEST OK (22 checks on
crafted ID3/untagged/read-only/junk files -- flagged-only
patching, protected/duplicate/read-only/unsupported report,
unchanged-not-rewritten, clearing, common/mixed prefill --
plus real ffmpeg .mp3/.flac/.m4a batch-retagged with titles
kept), run-tageditor-test.sh ALL PASS unchanged (164 PASS),
the new backend functions extracted verbatim into a QtCore
harness and run here (batchTagInfo prefill, saveBatchTags
report, playing track skipped, rescan fired), moc + syntax
compile of backend.h clean, qmllint warning kinds unchanged
(unresolved GlassUI/GlassMusic imports only). Still needs
the Arch build + a real library to verify live (multi-select
highlight, sheet in dark/light, a batch-retagged album
landing in Albums/Artists). Honest gaps: lyrics/cover-art/
date/track-number editing (preserved, not editable),
FLAC-in-Ogg/Speex read-only, chained/multiplexed Ogg and
fragmented/encrypted MP4 refused, APE tags neither read nor
written.

Date + track-number editing (Dec 19, 2026, app-depth chunk):
the "preserved, not editable" gap closes in both sheets --
the single Edit Tags sheet gains Date and Track rows, and
the batch sheet gains Apply-ticked Date/Track rows with the
same common/mixed prefill (a mixed track never shows one
track's number as everyone's). Date is YYYY, YYYY-MM,
YYYY-MM-DD or that plus a time (THH:MM[:SS], optional
Z/offset; single digits canonicalise, a real calendar date
is required, so 2021-02-29 refuses in the sheet); Track is
"n", "n/total" or "/total" (1..65535, n never past the
total). Per format: ID3v2.4 TDRC + TRCK, ID3v2.2/v2.3
TYE/TYER + TDA/TDAT (DDMM) + TIM/TIME (HHMM) + TRK/TRCK --
a date carrying seconds or a timezone refuses on those
versions (and on a WAV id3 chunk of those versions) instead
of being silently truncated -- FLAC/Ogg DATE + TRACKNUMBER
(a separate TRACKTOTAL/TOTALTRACKS entry folds into the
total on read and is written back inside TRACKNUMBER), MP4
©day + binary trkn, WAV through its id3 chunk with LIST
INFO ICRD/ITRK synced (ffmpeg's IPRT part folds into ITRK)
so a cleared date/track cannot refill from INFO. The
ID3v1 trailer's year and v1.1 track byte sync the same way
(the track byte only where setting it cannot truncate a
comment), and inspect gap-fills date/track from the trailer
and INFO exactly like the other fields. A date/track
already in a file that does not parse (a vinyl "A1", a
free-text year) is shown verbatim and kept byte-for-byte
when a save leaves it untouched -- only a newly entered
invalid value refuses, per file in batch with the reason in
the report; a file already matching a batch date/track
patch is unchanged and not rewritten. Verified:
tests/run-tageditor-test.sh ALL PASS (202 checks, was 164:
sample fields now carry date+track through every format's
existing preservation cases, plus validation/canonical-
isation, per-version ID3 date frames, stray-TDRC sync, raw
value preservation, ID3v1 year/track sync and clearing,
FLAC TRACKTOTAL folding, WAV ICRD/ITRK/IPRT sync, MP4
©day/trkn clear + total-only), run-batchtags-test.sh
BATCHTAGS TEST OK (30 checks, was 22: date/track patch,
mixed prefill, unchanged-not-rewritten, invalid per-file
refusals, clearing, and real ffmpeg .mp3/.flac/.m4a
batch-retagged with date+track), tracktags reader suite
unchanged 185/185, plus real ffmpeg-written
.mp3/.flac/.m4a/.ogg/.opus/.wav files retagged here:
ffprobe shows date=1956-01-27 + track=3/12 on all six and
ffmpeg decodes each cleanly. Backend moc + compile clean
against the archroot Qt (incl. QtMultimedia headers);
qmllint on the sheet QML shows only the pre-existing
unresolved-import warning classes. Still needs the Arch
build + a real library to verify live (sheets in dark/
light at the new height, a batch date landing across an
album). Honest gaps: lyrics/cover-art editing (preserved,
not editable), FLAC-in-Ogg/Speex read-only, chained/
multiplexed Ogg and fragmented/encrypted MP4 refused, APE
tags neither read nor written, and a FLAC YEAR entry or an
ID3 original-release date (TDOR/TORY) is preserved rather
than folded into Date.

Live Radio (Dec 23, 2026): the Radio sidebar view is real radio,
not only library mixes. A curated catalogue of public internet
stations (`src/radiostations.h`: Radio Paradise + Mellow, KEXP,
WNYC, SomaFM Groove Salad/Drone Zone/Secret Agent/Lush, Nightride,
Chillsynth, Plaza One, NPO 3FM/Radio 2/Radio 4) plays on the same
backend player as the library, so volume/mute, the now-playing bar,
mini player, Now Playing and MPRIS are one transport. Each station
carries fallback stream URLs tried in order (20 s connecting
timeout per URL); Connecting is stated until the player reports
buffered media, then Live with elapsed time, the stream's own
now-playing title when it sends one (never invented), Stop keeps
the station current and Play reconnects to the live edge (no
pause-buffer, seek/next/previous/shuffle/repeat/lyrics disabled
for radio rather than dead). Every URL failing -- or no audio
device -- lands in an honest Unavailable state with the reason and
tap-to-retry. Library genre/artist/favourites mixes remain below
the live shelf. Volume slider sits in the Radio header. Harness:
`tests/run-radiostations-test.sh` (catalogue https-only, unique
ids/URLs, fallback walk, radio identity, known states). State
changes log `glass-music radio: state=... station=...` for VM
guest-log proof.
