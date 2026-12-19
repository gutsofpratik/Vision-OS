#pragma once
#include "tracktags.h"
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <atomic>
#include <functional>

// The library scan itself, split out of the backend so it can run
// off the UI thread (the backend owns the QThread, progress and
// cancel wiring) and so tests/libraryscan-test.cpp can prove it
// with QtCore alone -- no QtMultimedia needed.
//
// One pass over the Music folder (subdirectories included): every
// audio file becomes one library row. Title/artist/albumArtist/
// album/genre/composer come from the embedded tags
// (src/tracktags.*, seek-based -- audio and cover art are never
// read), each field falling back on its own to the filename/folder
// facts ("Artist - Title" filename, track-number strip,
// Artist/Album folder layout, honest "Unknown Artist") exactly as
// the old synchronous scan resolved them. Format/size/mtime come
// from the filesystem; the favourite flag comes from the caller's
// snapshot (the backend re-applies the live list when it publishes,
// so a heart toggled mid-scan is never overwritten).
//
// Tags are cached by path and validated by size+mtime: the caller
// hands its cache in and gets the updated cache back, so rescans
// re-open only files that actually changed. A completed scan
// prunes the cache to the scanned set; a cancelled scan returns
// the input cache plus whatever was read before the cancel, unpruned,
// so cancelling never evicts the rest of the library's tags.
//
// Cancellation is cooperative and checked before every file: set
// the flag and the scan stops at the next file boundary, returning
// cancelled=true with the partial rows (the backend discards them
// and keeps the previous library on screen -- a half-scanned
// library is never presented as the library). Progress reports
// the running count of files processed; the total is unknowable
// until the walk ends, so there is deliberately no percentage.
namespace LibraryScan {

// Hard listing cap, unchanged from the synchronous scan: beyond it
// the result says so (truncated + capError()) instead of silently
// truncating.
inline constexpr int kTrackCap = 5000;
QString capError();

struct CachedTags {
    qint64 size = -1;
    qint64 modifiedMs = -1;
    TrackTags::Tags tags;
};
using TagCache = QHash<QString, CachedTags>;

struct Result {
    QVariantList tracks; // sorted by artist+title; partial if cancelled
    TagCache cache;      // completed: pruned; cancelled: merged, unpruned
    QString error;       // capError() when truncated, else empty
    bool cancelled = false;
    bool truncated = false;
    int scanned = 0;     // files turned into rows
};

// Called on the scanning thread with the running count, every 25
// files and once at the end of a completed scan.
using Progress = std::function<void(int scanned)>;

// Synchronous core: run it on a worker thread. `cache` is taken by
// value (the caller's copy is untouched while the scan runs).
// `cancel` may be null for an uncancellable scan.
Result scan(const QString& musicDir, const QStringList& favourites,
            TagCache cache, int cap = kTrackCap,
            const std::atomic<bool>* cancel = nullptr,
            const Progress& progress = {});

} // namespace LibraryScan
