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
// Honest scope: QFileSystemWatcher reports directory changes
// (files added, removed, renamed) -- it does not report a file
// edited in place under the same name. Auto-rescan therefore
// catches arrivals/departures/renames; retagging a file in place
// still needs the manual Rescan button, and the UI copy says the
// folder is watched, never that every edit is seen.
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
