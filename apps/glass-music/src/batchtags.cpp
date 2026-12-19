#include "batchtags.h"

#include <QFile>
#include <QFileInfo>
#include <QSet>

namespace BatchTags {

TagEditor::Fields merged(const TagEditor::Fields& current,
                         const Patch& patch) {
    TagEditor::Fields out = current;
    if (patch.setTitle) out.title = patch.values.title;
    if (patch.setArtists) out.artists = patch.values.artists;
    if (patch.setAlbumArtists)
        out.albumArtists = patch.values.albumArtists;
    if (patch.setAlbum) out.album = patch.values.album;
    if (patch.setGenres) out.genres = patch.values.genres;
    if (patch.setComposers) out.composers = patch.values.composers;
    if (patch.setDate) out.date = patch.values.date;
    if (patch.setTrack) out.track = patch.values.track;
    return TagEditor::normalize(out);
}

namespace {
// Read-only means the file carries no write permission bit at
// all. Checked on the bits, not access(): a root-owned process
// could force the write, but the user's read-only mark is the
// instruction. Symlinks resolve to their target, which is
// what TagEditor edits.
bool readOnlyFile(const QString& path) {
    const QFileInfo fi(path);
    const QString target = fi.canonicalFilePath();
    const QFile::Permissions perms =
        QFile::permissions(target.isEmpty() ? path : target);
    return !(perms & (QFile::WriteOwner | QFile::WriteGroup
                      | QFile::WriteOther));
}
} // namespace

Common common(const QStringList& paths,
              const QStringList& protectedPaths) {
    Common out;
    const QSet<QString> protectedSet(
        protectedPaths.begin(), protectedPaths.end());
    QSet<QString> seen;
    bool first = true;
    for (const QString& path : paths) {
        if (seen.contains(path)) continue;
        seen.insert(path);
        ++out.total;
        if (protectedSet.contains(path)) {
            ++out.protectedCount;
            continue;
        }
        const TagEditor::Info info = TagEditor::inspect(path);
        if (!info.supported) {
            ++out.unsupported;
            continue;
        }
        ++out.supported;
        const TagEditor::Fields f = TagEditor::normalize(info.fields);
        if (first) {
            out.fields = f;
            first = false;
            continue;
        }
        if (f.title != out.fields.title) out.mixedTitle = true;
        if (f.artists != out.fields.artists) out.mixedArtists = true;
        if (f.albumArtists != out.fields.albumArtists)
            out.mixedAlbumArtists = true;
        if (f.album != out.fields.album) out.mixedAlbum = true;
        if (f.genres != out.fields.genres) out.mixedGenres = true;
        if (f.composers != out.fields.composers)
            out.mixedComposers = true;
        if (f.date != out.fields.date) out.mixedDate = true;
        if (f.track != out.fields.track) out.mixedTrack = true;
    }
    // A mixed field prefills empty: the sheet must never show
    // one track's value as if it were everyone's.
    if (out.mixedTitle) out.fields.title.clear();
    if (out.mixedArtists) out.fields.artists.clear();
    if (out.mixedAlbumArtists) out.fields.albumArtists.clear();
    if (out.mixedAlbum) out.fields.album.clear();
    if (out.mixedGenres) out.fields.genres.clear();
    if (out.mixedComposers) out.fields.composers.clear();
    if (out.mixedDate) out.fields.date.clear();
    if (out.mixedTrack) out.fields.track.clear();
    return out;
}

Report apply(const QStringList& paths, const Patch& patch,
             const QStringList& protectedPaths) {
    Report report;
    const QSet<QString> protectedSet(
        protectedPaths.begin(), protectedPaths.end());
    QSet<QString> seen;
    for (const QString& path : paths) {
        Entry entry;
        entry.path = path;
        auto finish = [&](const QString& status,
                          const QString& reason = QString(),
                          const QString& format = QString()) {
            entry.status = status;
            entry.reason = reason;
            entry.format = format;
            if (status == QStringLiteral("updated")) ++report.updated;
            else if (status == QStringLiteral("unchanged"))
                ++report.unchanged;
            else if (status == QStringLiteral("refused"))
                ++report.refused;
            else ++report.skipped;
            report.entries.push_back(entry);
        };
        if (seen.contains(path)) {
            finish(QStringLiteral("skipped"),
                   QStringLiteral("Listed twice — edited once."));
            continue;
        }
        seen.insert(path);
        if (protectedSet.contains(path)) {
            finish(QStringLiteral("skipped"),
                   QStringLiteral("Loaded in the player. Stop "
                                  "playback, then edit its tags."));
            continue;
        }
        if (!patch.any()) {
            finish(QStringLiteral("skipped"),
                   QStringLiteral("No fields were marked to "
                                  "apply."));
            continue;
        }
        const TagEditor::Info info = TagEditor::inspect(path);
        if (!info.supported) {
            finish(QStringLiteral("refused"), info.reason);
            continue;
        }
        const TagEditor::Fields want = merged(info.fields, patch);
        if (want == TagEditor::normalize(info.fields)) {
            finish(QStringLiteral("unchanged"));
            continue;
        }
        if (readOnlyFile(path)) {
            finish(QStringLiteral("refused"),
                   QStringLiteral("The file is read-only, so "
                                  "its tags were not changed."));
            continue;
        }
        const TagEditor::Result result =
            TagEditor::write(path, want, info.size, info.mtimeMs);
        if (result.ok)
            finish(QStringLiteral("updated"), QString(),
                   result.format);
        else
            finish(QStringLiteral("refused"), result.error);
    }
    return report;
}

QString summaryText(const Report& report) {
    QStringList parts;
    if (report.updated)
        parts << QStringLiteral("%1 updated").arg(report.updated);
    if (report.unchanged)
        parts << QStringLiteral("%1 unchanged").arg(report.unchanged);
    if (report.refused)
        parts << QStringLiteral("%1 refused").arg(report.refused);
    if (report.skipped)
        parts << QStringLiteral("%1 skipped").arg(report.skipped);
    if (parts.isEmpty())
        return QStringLiteral("Nothing was changed.");
    return parts.join(QStringLiteral(" · "));
}

} // namespace BatchTags
