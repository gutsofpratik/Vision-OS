#pragma once
#include <QString>
#include <QStringList>
#include <functional>

// Disk-wide tag discovery: walk real folders and report every item
// whose `user.glass.tags` xattr carries at least one tag, so files
// tagged outside this app (copied in with xattrs intact, tagged by
// another tool, or indexed by a profile that was lost) reach the
// sidebar. The xattr is the only evidence consulted — a file with
// no readable tags is never reported, and nothing is inferred from
// names or locations.
//
// Honest limits, by design: the caller names the roots (Files
// passes the home folder and mounted volumes, not the whole root
// filesystem — system folders cannot hold user tags); symlinks are
// neither descended into nor reported (their tags belong to the
// target, which is found at its real path); Trash folders
// (".Trash", ".Trash-<uid>") and caller-named exclusions (the
// cache) are skipped, so a trashed tagged file is not resurrected;
// hidden items ARE included, because a tag on a hidden file is as
// real as any other. The walk is capped (items examined and items
// found) and reports `truncated` when a cap stopped it, so the
// caller can say the result may be incomplete instead of implying
// a full sweep. Unreadable folders are counted, not silently
// treated as empty.
namespace TagScan {

// The one xattr name tags live in (filesmodel.cpp writes it too).
inline constexpr const char* kTagXattr = "user.glass.tags";

struct Options {
    qint64 maxScanned = 200000; // entries examined before giving up
    int maxFound = 10000;       // tagged items collected
    QStringList excludeDirs;    // absolute dirs never entered/reported
};

struct Result {
    QStringList taggedPaths; // sorted, de-duplicated, absolute
    qint64 scanned = 0;      // entries examined (roots included)
    bool truncated = false;  // a cap stopped the walk early
    bool cancelled = false;  // the cancel callback fired
    int unreadableDirs = 0;  // folders that could not be listed
    QStringList missingRoots; // roots that do not exist / not dirs
};

// Parse the stored comma-joined value into clean tag names
// (trimmed, empties dropped, duplicates removed, order kept).
QStringList parseTags(const QByteArray& stored);

// Tags carried by one path, read from the xattr (empty when the
// file has none, the xattr is unreadable, or the value is blank).
QStringList readTags(const QString& path);

// Walk `roots` (nested/duplicate roots collapse to the outermost;
// a root that is a symlink is resolved first). `cancelled`, when
// given, is polled per entry; returning true stops the walk with
// whatever was found so far and Result::cancelled set.
Result scan(const QStringList& roots, const Options& options,
            const std::function<bool()>& cancelled = {});

} // namespace TagScan
