#pragma once
#include <QString>
#include <QStringList>
#include <algorithm>

// Filesystem-watch rules for auto-rescan, kept pure (QtCore only) so
// tests/librarywatch-test.cpp can prove them without a watcher or
// QtMultimedia. The backend owns the QFileSystemWatcher and the
// timer; this header owns which directories get watched and when a
// burst of change events becomes one rescan, so the decisions are
// testable and cannot drift from the scan's own file-type list.
//
// Honest scope: directory watches catch files added, removed or
// renamed; per-file watches (fileWatchSet below, capped) catch a
// track retagged/rewritten in place under the same name. Beyond
// the file cap an in-place edit still needs the manual Rescan
// button, and `truncated` says so instead of pretending the whole
// library is covered. An editor that saves by atomic replace
// drops the file watch (Qt removes it); the backend re-adds it on
// the change event and at every watch refresh, and the directory
// watch sees the replace itself either way.
namespace LibraryWatch {

// The audio types the library scan lists (src/libraryscan.cpp builds
// its name filters from this, so watch and scan agree by construction).
inline QStringList audioExtensions() {
    return {QStringLiteral("mp3"), QStringLiteral("flac"),
            QStringLiteral("ogg"), QStringLiteral("oga"),
            QStringLiteral("opus"), QStringLiteral("spx"),
            QStringLiteral("m4a"), QStringLiteral("wav"),
            QStringLiteral("aac")};
}
inline bool isAudioFile(const QString& path) {
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    if (dot < 0 || dot == path.size() - 1) return false;
    return audioExtensions().contains(
        path.mid(dot + 1).toLower());
}

// Watch-set cap: inotify watches are a finite per-user resource, so
// a huge tree watches the root plus the first subdirectories (sorted,
// so the choice is stable) and says so via `truncated` instead of
// silently pretending the whole tree is covered.
inline constexpr int kMaxWatchedDirs = 1024;

struct WatchSet {
    QStringList dirs;      // root first, then sorted subdirectories
    bool truncated = false;
};
inline WatchSet watchSet(const QString& root, QStringList subdirs,
                         int cap = kMaxWatchedDirs) {
    WatchSet out;
    if (root.isEmpty()) return out;
    cap = qMax(1, cap);
    subdirs.removeAll(root);
    subdirs.removeDuplicates();
    std::sort(subdirs.begin(), subdirs.end());
    out.dirs << root;
    for (const QString& dir : subdirs) {
        if (out.dirs.size() >= cap) {
            out.truncated = true;
            break;
        }
        out.dirs << dir;
    }
    return out;
}

// Per-file watches for in-place edits (retagging under the same
// name is invisible to directory watches). Each watched file is
// one inotify watch, on top of the directory set, so the cap is
// conservative; selection is sorted, so which files are covered
// is stable across rescans, and overflow sets `truncated` (the
// UI then says only part of the folder is watched). Only audio
// paths are watched -- sidecar .lrc edits are re-read when the
// lyrics panel opens, and cover art is never read at all.
inline constexpr int kMaxWatchedFiles = 2048;

struct FileWatchSet {
    QStringList files;     // sorted audio paths, capped
    bool truncated = false;
};
inline FileWatchSet fileWatchSet(QStringList paths,
                                 int cap = kMaxWatchedFiles) {
    FileWatchSet out;
    cap = qMax(0, cap);
    QStringList audio;
    for (const QString& path : paths)
        if (isAudioFile(path)) audio << path;
    audio.removeDuplicates();
    std::sort(audio.begin(), audio.end());
    for (const QString& path : audio) {
        if (out.files.size() >= cap) {
            out.truncated = true;
            break;
        }
        out.files << path;
    }
    return out;
}

// Debounce: copying an album fires a storm of directory events.
// One rescan runs after `quietMs` with no further change, but never
// later than `maxWaitMs` after the first change, so a long copy
// still refreshes the library while it runs. Times are injected
// (milliseconds, any epoch) so the harness drives the clock.
struct Debouncer {
    qint64 quietMs = 2000;
    qint64 maxWaitMs = 15000;
    qint64 firstChangeAt = -1;
    qint64 lastChangeAt = -1;

    bool pending() const { return firstChangeAt >= 0; }
    void noteChange(qint64 nowMs) {
        if (!pending()) firstChangeAt = nowMs;
        lastChangeAt = qMax(lastChangeAt, nowMs);
    }
    bool due(qint64 nowMs) const {
        if (!pending()) return false;
        return nowMs - lastChangeAt >= quietMs
            || nowMs - firstChangeAt >= maxWaitMs;
    }
    // Milliseconds until due() turns true; -1 when nothing pending,
    // 0 when already due. The backend arms its timer with this.
    qint64 delayMs(qint64 nowMs) const {
        if (!pending()) return -1;
        if (due(nowMs)) return 0;
        return qMin(lastChangeAt + quietMs,
                    firstChangeAt + maxWaitMs) - nowMs;
    }
    void reset() { firstChangeAt = lastChangeAt = -1; }
};

} // namespace LibraryWatch
