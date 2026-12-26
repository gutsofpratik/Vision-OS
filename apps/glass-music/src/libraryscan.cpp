#include "libraryscan.h"
#include "librarywatch.h"
#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>
#include <QVariantMap>
#include <algorithm>

namespace LibraryScan {

QString capError() {
    return QStringLiteral(
        "Showing the first 5,000 tracks — this library is larger "
        "than Music can list yet.");
}

namespace {
// Embedded tags, cached by path and validated by size+mtime so a
// rescan re-opens only files that actually changed.
TrackTags::Tags tagsFor(TagCache& cache, const QString& path,
                        qint64 size, qint64 modifiedMs) {
    const auto cached = cache.constFind(path);
    if (cached != cache.constEnd() && cached->size == size
            && cached->modifiedMs == modifiedMs)
        return cached->tags;
    TrackTags::Tags tags = TrackTags::fromEmbedded(path);
    cache.insert(path, CachedTags{size, modifiedMs, tags});
    return tags;
}
} // namespace

Result scan(const QString& musicDir, const QStringList& favourites,
            TagCache cache, int cap, const std::atomic<bool>* cancel,
            const Progress& progress) {
    Result result;
    cap = qMax(0, cap);
    const QSet<QString> favouriteSet(favourites.begin(),
                                     favourites.end());
    QSet<QString> scanned;
    // One extension list for scan + watcher (librarywatch.h).
    QStringList exts;
    for (const QString& ext : LibraryWatch::audioExtensions())
        exts << QStringLiteral("*.") + ext;
    QDirIterator it(musicDir, exts, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && result.tracks.size() < cap) {
        // Cooperative cancel, checked before every file so the
        // flag takes effect at the next file boundary even in a
        // library of tiny files.
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            result.cancelled = true;
            break;
        }
        QString path = it.next();
        QFileInfo fi(path);
        scanned.insert(path);
        // Filename/folder fallback facts, used per field only where
        // the embedded tags (below) carry nothing: "Artist - Title"
        // filename convention; anything else stays a plain title
        // with an honest Unknown Artist, album = containing folder.
        QString base = fi.completeBaseName();
        // Strip a leading track number ("01. ", "01 - ", "1 ") so it
        // is never mistaken for the artist. Batch748: a bare
        // (non-zero-padded) number separated by a space from an
        // "Artist - Title" remainder is part of the artist segment
        // ("3 Doors Down - Kryptonite", "30 Seconds to Mars - …",
        // "100 Gecs - …"), not a track number -- stripping it
        // renamed the artist. Zero-padded, dot and dash prefixes
        // are unambiguous track numbers and still strip, as does a
        // bare number with no artist separator after it.
        int digits = 0;
        while (digits < base.size() && base[digits].isDigit()) digits++;
        bool numericArtist = false;
        if (digits > 0 && digits < base.size()
                && base[digits] == QLatin1Char(' ')
                && base[0] != QLatin1Char('0')) {
            const QString after = base.mid(digits).trimmed();
            numericArtist = !after.isEmpty()
                && after[0] != QLatin1Char('-')
                && after[0] != QLatin1Char('.')
                && after.indexOf(QStringLiteral(" - ")) > 0;
        }
        if (!numericArtist && digits > 0 && digits <= 3
                && digits < base.size()
                && (base[digits] == QLatin1Char('.')
                    || base[digits] == QLatin1Char('-')
                    || base[digits] == QLatin1Char(' '))) {
            QString rest = base.mid(digits);
            while (!rest.isEmpty() && (rest[0] == QLatin1Char('.')
                   || rest[0] == QLatin1Char('-')
                   || rest[0] == QLatin1Char(' ')))
                rest = rest.mid(1);
            if (!rest.isEmpty()) base = rest;
        }
        QString artist = QStringLiteral("Unknown Artist"), title = base;
        int sep = base.indexOf(QStringLiteral(" - "));
        if (sep > 0 && sep + 3 < base.size()) {
            artist = base.left(sep).trimmed();
            title = base.mid(sep + 3).trimmed();
        }
        QString album = QFileInfo(fi.absolutePath()).fileName();
        if (fi.absolutePath() == musicDir)
            album = QStringLiteral("Music");
        else if (artist == QStringLiteral("Unknown Artist")) {
            // Artist/Album/track layout: the folder above the album
            // is the artist when it is not the Music folder itself.
            QString parent = QFileInfo(fi.absolutePath()).absolutePath();
            if (parent != musicDir && !parent.isEmpty())
                artist = QFileInfo(parent).fileName();
        }
        // Embedded tags (seek-based, src/tracktags.*, cached by
        // path+size+mtime): title/artist/album override the
        // filename/folder fallback field by field, genre/composer
        // group the Genres/Composers views; untagged tracks
        // honestly carry no genre/composer and keep the fallback
        // identity.
        const TrackTags::Tags tags = tagsFor(
            cache, path, fi.size(),
            fi.lastModified().toMSecsSinceEpoch());
        const TrackTags::Display display =
            TrackTags::resolveDisplay(tags, title, artist, album);
        result.tracks << QVariantMap{
            {QStringLiteral("title"), display.title},
            {QStringLiteral("artist"), display.artist},
            {QStringLiteral("albumArtist"), display.albumArtist},
            {QStringLiteral("album"), display.album},
            {QStringLiteral("genre"),
             tags.genres.join(QStringLiteral(", "))},
            {QStringLiteral("genres"), tags.genres},
            {QStringLiteral("composer"),
             tags.composers.join(QStringLiteral(", "))},
            {QStringLiteral("composers"), tags.composers},
            {QStringLiteral("path"), path},
            {QStringLiteral("folder"), fi.absolutePath()},
            {QStringLiteral("format"), fi.suffix().toUpper()},
            {QStringLiteral("sizeMB"),
             QString::number(fi.size() / 1048576.0, 'f', 1)},
            {QStringLiteral("sizeBytes"), fi.size()},
            {QStringLiteral("modified"),
             fi.lastModified().toString(QStringLiteral("yyyy-MM-dd"))},
            {QStringLiteral("modifiedEpoch"),
             fi.lastModified().toSecsSinceEpoch()},
            {QStringLiteral("favourite"),
             favouriteSet.contains(path)}};
        ++result.scanned;
        if (progress && result.scanned % 25 == 0)
            progress(result.scanned);
    }
    if (!result.cancelled) {
        // Drop cache entries for files no longer scanned (deleted,
        // moved, or past the cap) so the cache tracks the library.
        // A cancelled scan skips this: its scanned set is partial
        // and pruning to it would evict the unscanned remainder.
        for (auto cached = cache.begin(); cached != cache.end();) {
            if (scanned.contains(cached.key())) ++cached;
            else cached = cache.erase(cached);
        }
        result.truncated = result.tracks.size() >= cap && it.hasNext();
        if (result.truncated) result.error = capError();
        if (progress) progress(result.scanned);
    }
    std::sort(result.tracks.begin(), result.tracks.end(),
              [](const QVariant& a, const QVariant& b) {
        QString ka = a.toMap().value(QStringLiteral("artist")).toString()
                   + a.toMap().value(QStringLiteral("title")).toString();
        QString kb = b.toMap().value(QStringLiteral("artist")).toString()
                   + b.toMap().value(QStringLiteral("title")).toString();
        return ka.compare(kb, Qt::CaseInsensitive) < 0;
    });
    result.cache = std::move(cache);
    return result;
}

} // namespace LibraryScan
