#pragma once
#include <QDateTime>
#include <QString>
#include <QStringList>

// Finder "Group by" (View menu): items are ordered first by their
// group, then by the active sort within the group, and the views
// draw a header whenever the group label changes. Pure logic over
// plain values (no QFileInfo) so the harness can pin every bucket
// boundary without touching a disk. Keys: "none" (no grouping, the
// default), "name", "kind", "modified", "added", "size", "tags".
// Anything else is invalid and normalised to "none" — a hand-edited QSettings value
// must never produce a phantom grouping.
namespace grouping {

// Canonical key, or "none" for empty/unknown input.
QString normalisedKey(const QString& key);

// Header text for one item under `key`; "" when key is "none".
// `kind` is the model's Kind-column string ("Folder", "Image", …),
// `sizeBytes` is ignored for folders (recursive size is not
// computed, so folders form their own group under "size" rather
// than pretending to be 0 bytes), `date` is the mtime under
// "modified" and the birth time under "added" (when the item was
// created on this volume — the closest record Linux keeps to
// Finder's Date Added; a move within the volume does not reset
// it), may be invalid (filesystems without that timestamp, which
// group as "Unknown Date", never as Today), and `now` is
// injectable for tests.
// `tags` is the item's real tag list, read only under "tags": an
// item appears once, under its earliest tag in Finder order
// (preset colours Red…Grey first, then custom tags A–Z), so the
// group is deterministic whatever order the tags were stored in;
// untagged items form "No Tags". Stored tags are hand-writable
// xattr text: bidi/control/format characters never reach the
// header, an invisible-only tag groups as untagged, and a real
// tag named "No Tags" is labelled "No Tags (tag)" so it never
// merges into the untagged group. A negative `sizeBytes` groups
// as "Unknown Size" and an invalid `now` as "Unknown Date" —
// invalid input never fabricates a bucket.
QString labelFor(const QString& key, const QString& name,
                 const QString& kind, bool isDir, qint64 sizeBytes,
                 const QDateTime& date, const QDateTime& now,
                 const QStringList& tags = {});

// Group order: lower sorts first. Date buckets run newest-first
// (Today … Earlier, unknown last) regardless of sort direction,
// matching Finder; name runs A–Z with non-letters ("#") last;
// size runs smallest-first with Folders before every bucket;
// kind is alphabetical with Folder first (folders-first grammar);
// tags run preset colours in Finder order, then custom tags A–Z,
// with "No Tags" last.
// Labels sharing a rank are ordered by the caller comparing the
// label text itself.
int rankFor(const QString& key, const QString& label);

} // namespace grouping
