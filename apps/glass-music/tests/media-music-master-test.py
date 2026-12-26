#!/usr/bin/env python3
# Security batch950: Music must honour Settings Privacy >
# Media & Music master OFF. Media & Music has no portal table,
# so Settings enforces OFF against nothing (saved choice only);
# native glass-music never read the switch, so opening it still
# scanned ~/Music, loaded favourites/playlists, and local
# playback/tag/playlist writes still ran.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-music/src/backend.cpp").read_text()
header = (root / "apps/glass-music/src/backend.h").read_text()
fails = []
def check(ok, label):
    print(("PASS " if ok else "FAIL ") + label)
    if not ok: fails.append(label)

check("customize/privacy-cap-allow-apps-to-request-app-media-music" in backend,
      "exact Settings Media & Music master key read")
check("GlassWallpaper::sharedGet" in backend, "shared store read first")
check("glass-settings-team1/" in backend, "legacy Settings copy second")
check("mediaMusicMasterOn" in backend, "mediaMusicMasterOn helper exists")
check("Media & Music is off in Settings" in backend,
      "plain master-off note surfaced")
check("m_storesLoaded" in backend and "m_storesLoaded" in header,
      "stores-loaded guard prevents empty-state overwrite")
check("masterOn()" in header, "header getters gate exposure on master")

# Each gated entry point must consult the master before its
# first library/store/file action marker.
for fn, markers in [
    ("MusicBackend::MusicBackend", ["loadPlaylists()", "rescan()"]),
    ("void MusicBackend::rescan()", ["startScan()"]),
    ("void MusicBackend::startScan()", ["LibraryScan::scan"]),
    ("void MusicBackend::finishScan", ["m_tracks = std::move"]),
    ("void MusicBackend::refreshLibraryWatch()", ["QDirIterator"]),
    ("QVariantList MusicBackend::search", ["m_tracks"]),
    ("void MusicBackend::toggleFavourite", ["saveList("]),
    ("bool MusicBackend::openExternally", ["openUrlTrustedHandler"]),
    ("bool MusicBackend::revealInFolder", ["openUrlTrustedHandler"]),
    ("QVariantMap MusicBackend::tagEditInfo", ["TagEditor::inspect"]),
    ("QVariantMap MusicBackend::batchTagInfo", ["BatchTags::common"]),
    ("QVariantMap MusicBackend::saveBatchTags", ["BatchTags::apply"]),
    ("QString MusicBackend::saveTags", ["TagEditor::write"]),
    ("bool MusicBackend::savePlaylists()", ["saveList("]),
    ("bool MusicBackend::createPlaylist", ["m_playlists <<"]),
    ("bool MusicBackend::deletePlaylist", ["m_playlists.removeAt"]),
    ("bool MusicBackend::renamePlaylist", ["savePlaylists()"]),
    ("bool MusicBackend::addToPlaylist", ["savePlaylists()"]),
    ("bool MusicBackend::removeFromPlaylist", ["savePlaylists()"]),
    ("QVariantList MusicBackend::playlistTracks", ["PlaylistTracks::resolve"]),
    ("void MusicBackend::playTrack", ["startPlayback("]),
    ("void MusicBackend::enqueue", ["m_queue <<"]),
    ("void MusicBackend::loadLyrics", ["Lyrics::loadForTrack"]),
]:
    start = backend.find(fn)
    check(start >= 0, fn + " exists")
    body = backend[start:start + 3000] if start >= 0 else ""
    gate = min([i for i in (body.find("mediaMusicMasterOn"),
                            body.find("refuseIfMasterOff"))
                if i >= 0], default=-1)
    for marker in markers:
        act = body.find(marker)
        check(gate >= 0 and (act < 0 or gate < act),
              fn + " gate runs before " + marker)

print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
