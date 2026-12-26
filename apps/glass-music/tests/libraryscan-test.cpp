// Standalone harness for src/libraryscan.cpp: the off-thread
// library scan core. Proves the async rework preserved the old
// synchronous scan's behaviour -- tagged identity/genre/composer,
// filename/folder fallback per field, favourite snapshot, sorting,
// the 5,000 cap wording, tag cache (hit by path+size+mtime, prune
// on completion) -- and the new contract: cooperative cancel
// (before the first file and mid-scan via the progress callback)
// returning partial rows with an unpruned cache, progress counts
// with no invented total, and a clean run on a worker thread.
// Temp dir only; no real library touched.
#include "libraryscan.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cstdio>
#include <thread>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}
static void expect(const QString& what, const QString& got,
                   const QString& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got [%s] want [%s]\n", qPrintable(what),
                    qPrintable(got), qPrintable(want));
    }
}

static QString writeFile(const QDir& dir, const QString& name,
                         const QByteArray& bytes) {
    const QString path = dir.filePath(name);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size())
        std::printf("FAIL fixture write %s\n", qPrintable(name));
    return path;
}

// Minimal ID3v2.3 builder (same shape as tracktags-test.cpp).
static QByteArray be32(quint32 v) {
    QByteArray b;
    for (int shift = 24; shift >= 0; shift -= 8)
        b += char((v >> shift) & 0xFF);
    return b;
}
static QByteArray syncsafe(quint32 v) {
    QByteArray b;
    for (int shift = 21; shift >= 0; shift -= 7)
        b += char((v >> shift) & 0x7F);
    return b;
}
static QByteArray textFrame(const QByteArray& id, const QString& value) {
    const QByteArray body = QByteArray(1, char(3)) + value.toUtf8();
    return id + be32(quint32(body.size())) + QByteArray(2, char(0))
        + body;
}
static QByteArray id3Tag(const QByteArray& frames) {
    return QByteArray("ID3") + char(3) + char(0) + char(0)
        + syncsafe(quint32(frames.size())) + frames;
}

static QVariantMap rowFor(const QVariantList& tracks,
                          const QString& path) {
    for (const QVariant& v : tracks) {
        QVariantMap row = v.toMap();
        if (row.value(QStringLiteral("path")).toString() == path)
            return row;
    }
    return {};
}
static QString field(const QVariantList& tracks, const QString& path,
                     const QString& key) {
    return rowFor(tracks, path).value(key).toString();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        std::printf("FAIL temp dir\n");
        return 1;
    }
    const QDir music(tmp.filePath(QStringLiteral("Music")));
    QDir().mkpath(music.path());
    const QByteArray dummy("not really audio, no tags here");

    const QString first = writeFile(
        music, QStringLiteral("ArtistA/AlbumOne/01. First Song.mp3"),
        dummy);
    const QString tagged = writeFile(
        music, QStringLiteral("ArtistA/AlbumOne/Second.mp3"),
        id3Tag(textFrame("TIT2", QStringLiteral("Tagged Title"))
               + textFrame("TPE1", QStringLiteral("Tagged Artist"))
               + textFrame("TPE2", QStringLiteral("Album Artist"))
               + textFrame("TALB", QStringLiteral("Tagged Album"))
               + textFrame("TCON", QStringLiteral("Rock"))
               + textFrame("TCOM", QStringLiteral("The Composer")))
            + dummy);
    const QString loose = writeFile(
        music, QStringLiteral("Loose Tune.flac"), dummy);
    const QString rootSong = writeFile(
        music, QStringLiteral("Someone - Root Song.mp3"), dummy);
    const QString deep = writeFile(
        music, QStringLiteral("sub/Deep Cut.ogg"), dummy);
    writeFile(music, QStringLiteral("notes.txt"), dummy);

    // ---- completed scan: behaviour preserved ---------------------
    LibraryScan::TagCache seed;
    seed.insert(QStringLiteral("/ghost/gone.mp3"),
                LibraryScan::CachedTags{1, 1, {}});
    const LibraryScan::Result done = LibraryScan::scan(
        music.path(), {tagged}, seed);
    check(!done.cancelled, "completed scan is not cancelled");
    check(!done.truncated, "small library is not truncated");
    check(done.error.isEmpty(), "completed scan has no error");
    check(done.scanned == 5, "five audio files scanned, txt ignored");
    check(done.tracks.size() == 5, "five rows published");

    expect(QStringLiteral("tagged title"),
           field(done.tracks, tagged, QStringLiteral("title")),
           QStringLiteral("Tagged Title"));
    expect(QStringLiteral("tagged artist"),
           field(done.tracks, tagged, QStringLiteral("artist")),
           QStringLiteral("Tagged Artist"));
    expect(QStringLiteral("tagged album artist"),
           field(done.tracks, tagged, QStringLiteral("albumArtist")),
           QStringLiteral("Album Artist"));
    expect(QStringLiteral("tagged album"),
           field(done.tracks, tagged, QStringLiteral("album")),
           QStringLiteral("Tagged Album"));
    expect(QStringLiteral("tagged genre"),
           field(done.tracks, tagged, QStringLiteral("genre")),
           QStringLiteral("Rock"));
    expect(QStringLiteral("tagged composer"),
           field(done.tracks, tagged, QStringLiteral("composer")),
           QStringLiteral("The Composer"));
    check(rowFor(done.tracks, tagged)
              .value(QStringLiteral("favourite")).toBool(),
          "favourite snapshot flag set");
    check(!rowFor(done.tracks, first)
               .value(QStringLiteral("favourite")).toBool(),
          "non-favourite flag clear");

    expect(QStringLiteral("track number stripped"),
           field(done.tracks, first, QStringLiteral("title")),
           QStringLiteral("First Song"));
    expect(QStringLiteral("folder artist"),
           field(done.tracks, first, QStringLiteral("artist")),
           QStringLiteral("ArtistA"));
    expect(QStringLiteral("folder album"),
           field(done.tracks, first, QStringLiteral("album")),
           QStringLiteral("AlbumOne"));
    expect(QStringLiteral("filename artist split"),
           field(done.tracks, rootSong, QStringLiteral("artist")),
           QStringLiteral("Someone"));
    expect(QStringLiteral("filename title split"),
           field(done.tracks, rootSong, QStringLiteral("title")),
           QStringLiteral("Root Song"));
    expect(QStringLiteral("root album is Music"),
           field(done.tracks, rootSong, QStringLiteral("album")),
           QStringLiteral("Music"));
    expect(QStringLiteral("loose file honest unknown artist"),
           field(done.tracks, loose, QStringLiteral("artist")),
           QStringLiteral("Unknown Artist"));
    expect(QStringLiteral("subfolder album, unknown artist"),
           field(done.tracks, deep, QStringLiteral("album")),
           QStringLiteral("sub"));
    expect(QStringLiteral("format uppercased"),
           field(done.tracks, loose, QStringLiteral("format")),
           QStringLiteral("FLAC"));
    check(rowFor(done.tracks, loose)
                  .value(QStringLiteral("sizeBytes")).toLongLong()
              == dummy.size(),
          "sizeBytes from the filesystem");

    // Sorted by artist+title, case-insensitive (old scan order).
    QStringList order;
    for (const QVariant& v : done.tracks)
        order << v.toMap().value(QStringLiteral("artist")).toString()
            + QLatin1Char('/')
            + v.toMap().value(QStringLiteral("title")).toString();
    QStringList sorted = order;
    std::sort(sorted.begin(), sorted.end(),
              [](const QString& a, const QString& b) {
                  return a.compare(b, Qt::CaseInsensitive) < 0;
              });
    check(order == sorted, "rows sorted by artist+title");

    // Cache: pruned to the scanned set, ghost evicted, tags kept.
    check(done.cache.size() == 5, "cache pruned to scanned set");
    check(!done.cache.contains(QStringLiteral("/ghost/gone.mp3")),
          "ghost cache entry pruned on completion");
    expect(QStringLiteral("cached tagged title"),
           done.cache.value(tagged).tags.title,
           QStringLiteral("Tagged Title"));

    // ---- cache hit / stale entry ---------------------------------
    const QFileInfo firstInfo(first);
    TrackTags::Tags sentinel;
    sentinel.title = QStringLiteral("Sentinel Title");
    LibraryScan::TagCache hitCache;
    hitCache.insert(first, LibraryScan::CachedTags{
                               firstInfo.size(),
                               firstInfo.lastModified()
                                   .toMSecsSinceEpoch(),
                               sentinel});
    const LibraryScan::Result hit = LibraryScan::scan(
        music.path(), {}, hitCache);
    expect(QStringLiteral("cache hit wins over re-read"),
           field(hit.tracks, first, QStringLiteral("title")),
           QStringLiteral("Sentinel Title"));

    LibraryScan::TagCache staleCache;
    staleCache.insert(first, LibraryScan::CachedTags{
                                 firstInfo.size(), 1, sentinel});
    const LibraryScan::Result stale = LibraryScan::scan(
        music.path(), {}, staleCache);
    expect(QStringLiteral("stale mtime re-reads the file"),
           field(stale.tracks, first, QStringLiteral("title")),
           QStringLiteral("First Song"));

    // ---- cap ------------------------------------------------------
    const LibraryScan::Result capped = LibraryScan::scan(
        music.path(), {}, {}, 2);
    check(capped.tracks.size() == 2 && capped.scanned == 2,
          "cap stops at the limit");
    check(capped.truncated, "over-cap library is truncated");
    expect(QStringLiteral("cap wording unchanged"), capped.error,
           LibraryScan::capError());
    check(capped.cache.size() == 2, "cache pruned to capped set");
    const LibraryScan::Result exact = LibraryScan::scan(
        music.path(), {}, {}, 5);
    check(!exact.truncated && exact.error.isEmpty(),
          "exactly-at-cap is not truncated");

    // ---- cancel before the first file ----------------------------
    std::atomic<bool> preCancel{true};
    const LibraryScan::Result pre = LibraryScan::scan(
        music.path(), {}, seed, LibraryScan::kTrackCap, &preCancel);
    check(pre.cancelled, "pre-set cancel is honoured");
    check(pre.scanned == 0 && pre.tracks.isEmpty(),
          "pre-set cancel scans nothing");
    check(pre.cache.contains(QStringLiteral("/ghost/gone.mp3")),
          "cancelled scan does not prune the cache");
    check(pre.error.isEmpty() && !pre.truncated,
          "cancelled scan claims no truncation");

    // ---- progress + cancel mid-scan ------------------------------
    const QDir many(tmp.filePath(QStringLiteral("Many")));
    QDir().mkpath(many.path());
    for (int i = 0; i < 60; ++i)
        writeFile(many,
                  QStringLiteral("track%1.mp3")
                      .arg(i, 2, 10, QLatin1Char('0')),
                  dummy);

    QList<int> progressCalls;
    const LibraryScan::Result full = LibraryScan::scan(
        many.path(), {}, {}, LibraryScan::kTrackCap, nullptr,
        [&progressCalls](int scanned) { progressCalls << scanned; });
    check(full.scanned == 60 && !full.cancelled,
          "sixty-file scan completes");
    check(progressCalls == QList<int>({25, 50, 60}),
          "progress every 25 plus a final count");

    std::atomic<bool> cancel{false};
    QList<int> cancelCalls;
    LibraryScan::TagCache ghostSeed;
    ghostSeed.insert(QStringLiteral("/ghost/gone.mp3"),
                     LibraryScan::CachedTags{1, 1, {}});
    const LibraryScan::Result stopped = LibraryScan::scan(
        many.path(), {}, ghostSeed, LibraryScan::kTrackCap, &cancel,
        [&cancel, &cancelCalls](int scanned) {
            cancelCalls << scanned;
            cancel.store(true);
        });
    check(stopped.cancelled, "mid-scan cancel is honoured");
    check(stopped.scanned == 25 && stopped.tracks.size() == 25,
          "cancel stops at the next file boundary");
    check(cancelCalls == QList<int>({25}),
          "no final progress call after cancel");
    check(stopped.cache.size() == 26
              && stopped.cache.contains(
                     QStringLiteral("/ghost/gone.mp3")),
          "cancelled cache merges new tags, keeps the rest");

    // ---- empty / missing folder ----------------------------------
    const QDir empty(tmp.filePath(QStringLiteral("Empty")));
    QDir().mkpath(empty.path());
    const LibraryScan::Result none = LibraryScan::scan(
        empty.path(), {}, seed);
    check(none.scanned == 0 && none.tracks.isEmpty()
              && !none.cancelled && !none.truncated
              && none.error.isEmpty(),
          "empty folder scans honestly empty");
    check(none.cache.isEmpty(), "empty scan prunes the cache");
    const LibraryScan::Result missing = LibraryScan::scan(
        tmp.filePath(QStringLiteral("does-not-exist")), {}, {});
    check(missing.scanned == 0 && !missing.cancelled,
          "missing folder does not crash or fake rows");

    // ---- off-thread contract -------------------------------------
    // The backend runs this core on a QThread; prove it needs no
    // GUI thread by running it on a plain worker thread here.
    LibraryScan::Result threaded;
    std::thread worker([&] {
        threaded = LibraryScan::scan(music.path(), {loose}, {});
    });
    worker.join();
    check(threaded.scanned == 5 && threaded.tracks.size() == 5,
          "scan runs clean on a worker thread");
    check(rowFor(threaded.tracks, loose)
              .value(QStringLiteral("favourite")).toBool(),
          "worker-thread rows carry the favourite snapshot");

    // ---- numeric artist names (batch748) -------------------------
    // A leading number separated by a space is part of the artist
    // segment in "Artist - Title" filenames ("3 Doors Down",
    // "30 Seconds to Mars", "100 Gecs"), not a track number: the
    // old strip renamed the artist. Zero-padded / dot / dash track
    // prefixes and bare track numbers still strip.
    const QDir names(tmp.filePath(QStringLiteral("Names")));
    QDir().mkpath(names.path());
    const QString doors = writeFile(
        names, QStringLiteral("3 Doors Down - Kryptonite.mp3"), dummy);
    const QString mars = writeFile(
        names, QStringLiteral("30 Seconds to Mars - The Kill.mp3"),
        dummy);
    const QString gecs = writeFile(
        names, QStringLiteral("100 Gecs - Money Machine.mp3"), dummy);
    const QString padded = writeFile(
        names, QStringLiteral("01 Someone - Padded Song.mp3"), dummy);
    const QString dashed = writeFile(
        names, QStringLiteral("3 - Someone - Dashed Song.mp3"), dummy);
    const QString bare = writeFile(
        names, QStringLiteral("01 Bare Song.mp3"), dummy);
    const QString numericTitle = writeFile(
        names, QStringLiteral("Someone - 7 Years.mp3"), dummy);
    const LibraryScan::Result named =
        LibraryScan::scan(names.path(), {}, {});
    expect(QStringLiteral("numeric artist kept (3 Doors Down)"),
           field(named.tracks, doors, QStringLiteral("artist")),
           QStringLiteral("3 Doors Down"));
    expect(QStringLiteral("numeric artist title"),
           field(named.tracks, doors, QStringLiteral("title")),
           QStringLiteral("Kryptonite"));
    expect(QStringLiteral("numeric artist kept (30 Seconds)"),
           field(named.tracks, mars, QStringLiteral("artist")),
           QStringLiteral("30 Seconds to Mars"));
    expect(QStringLiteral("numeric artist kept (100 Gecs)"),
           field(named.tracks, gecs, QStringLiteral("artist")),
           QStringLiteral("100 Gecs"));
    expect(QStringLiteral("zero-padded track still stripped"),
           field(named.tracks, padded, QStringLiteral("artist")),
           QStringLiteral("Someone"));
    expect(QStringLiteral("dash track still stripped"),
           field(named.tracks, dashed, QStringLiteral("artist")),
           QStringLiteral("Someone"));
    expect(QStringLiteral("bare track number still stripped"),
           field(named.tracks, bare, QStringLiteral("title")),
           QStringLiteral("Bare Song"));
    expect(QStringLiteral("numeric title kept"),
           field(named.tracks, numericTitle, QStringLiteral("title")),
           QStringLiteral("7 Years"));

    // ---- batch993: reading order, field by field ----------------
    // The scan sorted by artist+title concatenated with no
    // separator in codepoint order: "AA/Aaa" beat "A/Zzz" (the
    // title leaked into the artist comparison), Émile sorted
    // after Zebra, and Studio 10 / Track 10 read before 2.
    // Same artist+title also kept directory-walk order.
    const QDir orderDir(tmp.filePath(QStringLiteral("Order")));
    QDir().mkpath(orderDir.path());
    const QStringList orderFiles = {
        QStringLiteral("Zebra - Song.mp3"),
        QStringLiteral("Studio 10 - Song.mp3"),
        QStringLiteral("AA - Aaa.mp3"),
        QStringLiteral("Alice - Track 10.mp3"),
        QString::fromUtf8("\xc3\x89mile - Song.mp3"),
        QStringLiteral("A - Zzz.mp3"),
        QStringLiteral("Studio 2 - Song.mp3"),
        QStringLiteral("Alice - Track 2.mp3"),
        QStringLiteral("zzz-album/Alice - Zsame.mp3"),
        QStringLiteral("aaa-album/Alice - Zsame.mp3"),
    };
    for (const QString& name : orderFiles)
        writeFile(orderDir, name, dummy);
    const LibraryScan::Result ordered = LibraryScan::scan(
        orderDir.path(), {}, {});
    QStringList gotOrder;
    for (const QVariant& v : ordered.tracks) {
        const QVariantMap m = v.toMap();
        gotOrder << m.value(QStringLiteral("artist")).toString()
            + QLatin1Char('/')
            + m.value(QStringLiteral("title")).toString()
            + QLatin1Char('/')
            + m.value(QStringLiteral("album")).toString();
    }
    std::printf("batch993 order: %s\n",
                qPrintable(gotOrder.join(QStringLiteral(", "))));
    const QStringList wantOrder = {
        QStringLiteral("A/Zzz/Music"),
        QStringLiteral("AA/Aaa/Music"),
        QStringLiteral("Alice/Track 2/Music"),
        QStringLiteral("Alice/Track 10/Music"),
        QStringLiteral("Alice/Zsame/aaa-album"),
        QStringLiteral("Alice/Zsame/zzz-album"),
        QString::fromUtf8("\xc3\x89mile/Song/Music"),
        QStringLiteral("Studio 2/Song/Music"),
        QStringLiteral("Studio 10/Song/Music"),
        QStringLiteral("Zebra/Song/Music"),
    };
    check(ordered.tracks.size() == wantOrder.size(),
          "batch993 all order fixtures scanned");
    check(gotOrder == wantOrder,
          "batch993 tracks in artist/title reading order");

    std::printf("%d checks, %s\n", checks,
                failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
