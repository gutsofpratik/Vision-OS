#pragma once
#include <QDateTime>
#include <QString>

// Finder "Group by" (View menu): items are ordered first by their
// group, then by the active sort within the group, and the views
// draw a header whenever the group label changes. Pure logic over
// plain values (no QFileInfo) so the harness can pin every bucket
// boundary without touching a disk. Keys: "none" (no grouping, the
// default), "name", "kind", "modified", "size". Anything else is
// invalid and normalised to "none" — a hand-edited QSettings value
// must never produce a phantom grouping.
namespace grouping {

// Canonical key, or "none" for empty/unknown input.
QString normalisedKey(const QString& key);

// Header text for one item under `key`; "" when key is "none".
// `kind` is the model's Kind-column string ("Folder", "Image", …),
// `sizeBytes` is ignored for folders (recursive size is not
// computed, so folders form their own group under "size" rather
// than pretending to be 0 bytes), `modified` may be invalid
// (filesystems without mtime) and `now` is injectable for tests.
QString labelFor(const QString& key, const QString& name,
                 const QString& kind, bool isDir, qint64 sizeBytes,
                 const QDateTime& modified, const QDateTime& now);

// Group order: lower sorts first. Date buckets run newest-first
// (Today … Earlier, unknown last) regardless of sort direction,
// matching Finder; name runs A–Z with non-letters ("#") last;
// size runs smallest-first with Folders before every bucket;
// kind is alphabetical with Folder first (folders-first grammar).
// Labels sharing a rank are ordered by the caller comparing the
// label text itself.
int rankFor(const QString& key, const QString& label);

} // namespace grouping
