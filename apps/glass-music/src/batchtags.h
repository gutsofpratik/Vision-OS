#pragma once
#include "tageditor.h"
#include <QStringList>
#include <QVector>

// Batch tag editing (the long-labelled gap): apply the same
// field changes to many tracks at once -- an album's artist /
// album / genre in one save instead of track by track. Built
// entirely on TagEditor, so every format rule, preservation
// guarantee and refusal reason is the single-file editor's;
// this layer owns only the batch semantics:
//
//   - A Patch names the fields to change; unflagged fields keep
//     each file's own embedded values (a batch album fix never
//     rewrites titles). A flagged field set empty clears that
//     tag on every file, exactly like the single sheet.
//   - Every file is judged on its own: unsupported/corrupt
//     formats, read-only files (no write permission bit on the
//     file itself -- respected even where the process could
//     force it), protected paths (the track loaded in the
//     player) and duplicates are refused/skipped per file with
//     the reason stated, and the rest still save. One bad file
//     never blocks or rolls back the others, and the report
//     says per file what really happened.
//   - A file whose merged fields already match the patch is
//     "unchanged" and is not rewritten (mtime untouched).
//   - Writes keep TagEditor's guards: atomic replace, the
//     size+mtime read at inspect() must still match at write,
//     and success is verified by re-reading the file.
namespace BatchTags {

// The fields to apply. `values` carries the new value for each
// flagged field; unflagged values are ignored.
struct Patch {
    bool setTitle = false;
    bool setArtists = false;
    bool setAlbumArtists = false;
    bool setAlbum = false;
    bool setGenres = false;
    bool setComposers = false;
    bool setDate = false;
    bool setTrack = false;
    TagEditor::Fields values;
    bool any() const {
        return setTitle || setArtists || setAlbumArtists
            || setAlbum || setGenres || setComposers
            || setDate || setTrack;
    }
};

struct Entry {
    QString path;
    // "updated" | "unchanged" | "refused" | "skipped"
    QString status;
    QString reason; // verbatim for refused/skipped, "" else
    QString format; // format written, for updated
};

struct Report {
    QVector<Entry> entries; // input order, duplicates included
    int updated = 0;
    int unchanged = 0;
    int refused = 0;
    int skipped = 0;
};

// Merge one file's current fields with the patch (flagged
// fields replaced, the rest kept), normalised the way write()
// normalises. Pure; exposed for the harness.
TagEditor::Fields merged(const TagEditor::Fields& current,
                         const Patch& patch);

// What a batch sheet can prefill: the value every supported
// file agrees on per field, or mixed=true where they differ
// (the sheet shows "Mixed" and only overwrites on an explicit
// Apply tick). Unsupported/protected files do not vote.
struct Common {
    int total = 0;
    int supported = 0;
    int unsupported = 0;
    int protectedCount = 0;
    TagEditor::Fields fields; // agreed values ("" / empty if mixed)
    bool mixedTitle = false;
    bool mixedArtists = false;
    bool mixedAlbumArtists = false;
    bool mixedAlbum = false;
    bool mixedGenres = false;
    bool mixedComposers = false;
    bool mixedDate = false;
    bool mixedTrack = false;
};
Common common(const QStringList& paths,
              const QStringList& protectedPaths = {});

// Apply the patch to every path. protectedPaths are skipped
// with the player reason (the backend passes the loaded
// track); duplicates after the first are skipped as such.
Report apply(const QStringList& paths, const Patch& patch,
             const QStringList& protectedPaths = {});

// One-line summary for the sheet: "3 updated · 1 unchanged ·
// 1 refused · 1 skipped" (zero counts omitted, except an
// all-zero report which states nothing was done).
QString summaryText(const Report& report);

} // namespace BatchTags
