#pragma once
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

// Exact-duplicate detection for the Utilities > Duplicates view
// (macOS Photos grammar). "Duplicate" here means byte-for-byte
// identical files, proven by SHA-256 — never visual similarity:
// a resized/recompressed/edited copy of the same picture is NOT
// flagged, and the UI says so. Kept dependency-free (QtCore only)
// so tests/duplicates-test.cpp can exercise it without a GUI.
//
// Efficiency + safety rules, in one place:
//  - files are grouped by size first; only size-colliding files
//    are hashed, so a library of unique sizes costs no reads;
//  - zero-byte files are never duplicates (nothing to reclaim,
//    and an empty file is usually a failed import, not a copy);
//  - a file that cannot be read, or whose size changes while it
//    is being hashed, is counted unreadable and never grouped;
//  - the same file handed in twice -- same path, a symlink to
//    it, a symlinked folder, or a ./ ../ spelling -- is one
//    photo, not a duplicate (merging it would trash the only
//    real copy); hardlinks are distinct entries and still group.
namespace GlassDuplicates {

struct Group {
    QStringList paths; // sorted, case-insensitive
    qint64 sizeBytes = 0;
    QString sha256;    // lowercase hex, shared by every path
    // Space actually freed by keeping one copy and trashing the
    // rest (hardlinked copies would free less; see README gaps).
    qint64 reclaimableBytes() const {
        return paths.size() > 1
            ? sizeBytes * (paths.size() - 1) : 0;
    }
};

struct ScanResult {
    QList<Group> groups; // most reclaimable first
    int scanned = 0;     // distinct paths considered
    int hashed = 0;      // files actually read (size collisions)
    int unreadable = 0;  // missing / unreadable / changed mid-read
    int extraCount = 0;  // copies beyond the first, all groups
    qint64 reclaimableBytes = 0;
    bool cancelled = false;
};

// Scan `paths` for exact duplicates. `cancelled`, when given, is
// polled between files and between hash chunks; a cancelled scan
// returns what it had proven so far with cancelled=true, and the
// caller must not present that as a complete result.
ScanResult findExactDuplicates(
    const QStringList& paths,
    const std::function<bool()>& cancelled = {});

// SHA-256 (lowercase hex) of a file's contents, streamed in
// chunks. "" when the file is missing/unreadable/empty, or when
// `expectedSize` >= 0 and the bytes read do not match it (the
// file changed under us — its hash would prove nothing).
QString sha256OfFile(const QString& path,
                     qint64 expectedSize = -1,
                     const std::function<bool()>& cancelled = {});

// True only when both files exist, are non-empty, same size, and
// hash identically right now. This is the merge-time re-check:
// a copy edited after the scan must not be trashed on the
// strength of a stale scan result.
bool stillIdentical(const QString& a, const QString& b);

// Which copy a merge should keep: a favourite wins (its flag is
// the user's own mark); otherwise the copy inside an album
// folder wins over one loose in ~/Pictures (keeping it preserves
// the album membership, and it still shows in All Photos);
// ties break on the path itself so the choice is deterministic.
// "" for an empty list. Favourite transfer for the copies that
// lose is the backend's job, not this function's.
QString suggestedKeeper(const QStringList& paths,
                        const QStringList& favourites);

} // namespace GlassDuplicates
