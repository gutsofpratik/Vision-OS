# glass-music — Music (APPS B1 deepening, 2026-12-18)

macOS-first local library on `glass-ui`: unified toolbar + traffic
lights, 13px density, hairlines, blue ON, dark + light via Theme,
original drawn icons and generated-gradient artwork (deterministic per
album; no borrowed artwork). GlassWindow root.

Real function, nothing streamed or seeded:
- Sidebar: Songs / Albums (grid) / Artists / Favourites / Recently
  Added, plus Playlists (create/delete, add/remove tracks, persisted
  JSON in the app data dir; right-click a playlist to delete it).
- Track table: Title/Artist/Album/Format/Size, search across all
  three, favourite hearts, right-click menu (Play, Add to Up Next,
  Favourite, Add to <playlist>, Remove from Playlist, Show in Folder).
- Up Next queue panel: add, remove, clear; Next plays the queue first.
- Now-playing bar: artwork, title/artist/album, prev/play/next,
  favourite, queue toggle.

Honest limit, stated in the bar itself: QtMultimedia is not in this
build, so Play opens the track in the system default player. There is
no in-app progress bar, duration (shown as —:—) or volume, and the
"Opened in default player" label does not claim playback state.
Artist/title come from "Artist - Title" filenames and album from the
folder name; embedded ID3/FLAC tags are not read (no tag reader in
this build) and the sidebar says so. Adding QtMultimedia (Arch
`qt6-multimedia` + CMake/QML wiring) is the unlock for real playback,
duration and tag reading.

Build order: `glass-ui` first, then this package.

Team 4 pass (2026-12-18): Search row focuses the search capsule and
typing jumps to Songs; Home "Recently Added" is now truly newest
albums; sortable Title/Artist/Album/Format/Size headers plus an
honest Time column (—:—, no duration without QtMultimedia);
playlist rename; Previous walks real play history; shuffle never
repeats the current track; Up/Down/Space/Ctrl+F keyboard; cached
track/album/artist derivations, view fade + queue fade, album hover
lift. Filename parsing strips track numbers and uses the
Artist/Album folder layout. Still missing: in-app playback,
duration, volume, lyrics, tags, genres/composers, mini player —
all gated on QtMultimedia / a tag reader.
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
the primary when empty/unchanged, reserved error line. Still missing:
in-app playback/duration/volume/lyrics/tags (QtMultimedia + tag
reader), mini player.
