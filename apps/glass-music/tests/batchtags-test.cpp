// Harness: batch tag editing (src/batchtags.*) on real files
// in a temp dir -- a patch applies only its flagged fields,
// per-file refusals (unsupported, read-only, protected,
// duplicate) never block the rest, unchanged files are not
// rewritten, common/mixed prefill is honest, and the report
// counts what really happened. Fixtures are crafted ID3 /
// untagged-MPEG / junk bytes like tageditor-test; when ffmpeg
// is installed, real .mp3/.flac/.m4a files are batch-retagged
// too (SKIP printed when absent).
#include "batchtags.h"
#include "tageditor.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}

static QByteArray syncsafe(quint32 v) {
    QByteArray b;
    b += char((v >> 21) & 0x7F); b += char((v >> 14) & 0x7F);
    b += char((v >> 7) & 0x7F); b += char(v & 0x7F);
    return b;
}
static QByteArray be32(quint32 v) {
    QByteArray b;
    b += char(v >> 24); b += char(v >> 16);
    b += char(v >> 8); b += char(v);
    return b;
}
// ID3v2.3 text frame, UTF-16+BOM like real taggers.
static QByteArray frame23(const char* id, const QString& value) {
    QByteArray body;
    body += char(1); body += char(0xFF); body += char(0xFE);
    for (char16_t u : value.toStdU16String()) {
        body += char(u & 0xFF); body += char(u >> 8);
    }
    return QByteArray(id) + be32(quint32(body.size()))
        + QByteArray(2, '\0') + body;
}
static const QByteArray kAudio =
    QByteArrayLiteral("\xFF\xFB\x90\x00") + QByteArray(500, '\x55');
static QByteArray mp3With(const QString& title,
                          const QString& artist,
                          const QString& album) {
    QByteArray frames;
    if (!title.isEmpty()) frames += frame23("TIT2", title);
    if (!artist.isEmpty()) frames += frame23("TPE1", artist);
    if (!album.isEmpty()) frames += frame23("TALB", album);
    QByteArray tag = QByteArrayLiteral("ID3");
    tag += char(3); tag += char(0); tag += char(0);
    tag += syncsafe(quint32(frames.size() + 64));
    tag += frames + QByteArray(64, '\0');
    return tag + kAudio;
}
static bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly)
        && f.write(bytes) == bytes.size();
}
static TagEditor::Fields fieldsOf(const QString& path) {
    return TagEditor::inspect(path).fields;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir");
    const QString d = dir.path() + QLatin1Char('/');
    const QString a = d + QStringLiteral("a.mp3");
    const QString b = d + QStringLiteral("b.mp3");
    const QString c = d + QStringLiteral("c.mp3"); // untagged
    const QString ro = d + QStringLiteral("ro.mp3");
    const QString junk = d + QStringLiteral("junk.mp3");
    writeFile(a, mp3With(QStringLiteral("One"),
                         QStringLiteral("Old Artist"),
                         QStringLiteral("Old Album")));
    writeFile(b, mp3With(QStringLiteral("Two"),
                         QStringLiteral("Old Artist"),
                         QStringLiteral("Old Album")));
    writeFile(c, kAudio);
    writeFile(ro, mp3With(QStringLiteral("Locked"),
                          QStringLiteral("Old Artist"),
                          QStringLiteral("Old Album")));
    writeFile(junk, QByteArrayLiteral("not audio at all"));
    QFile::setPermissions(ro, QFile::ReadOwner | QFile::ReadGroup
                                  | QFile::ReadOther);

    // Common/mixed prefill: artist+album agree, title mixed,
    // junk unsupported and does not vote.
    const BatchTags::Common common =
        BatchTags::common({a, b, junk});
    check(common.total == 3 && common.supported == 2
              && common.unsupported == 1,
          "common counts supported/unsupported");
    check(common.fields.artists
                  == QStringList{QStringLiteral("Old Artist")}
              && common.fields.album
                     == QStringLiteral("Old Album")
              && !common.mixedArtists && !common.mixedAlbum,
          "agreed fields prefill");
    check(common.mixedTitle && common.fields.title.isEmpty(),
          "mixed title prefills empty, never one track's value");

    // Patch: artist + album + genre; titles untouched.
    BatchTags::Patch patch;
    patch.setArtists = true;
    patch.values.artists = {QStringLiteral("New Artist")};
    patch.setAlbum = true;
    patch.values.album = QStringLiteral("New Album");
    patch.setGenres = true;
    patch.values.genres = {QStringLiteral("Rock")};
    const qint64 roMtime =
        QFileInfo(ro).lastModified().toMSecsSinceEpoch();
    const BatchTags::Report report = BatchTags::apply(
        {a, b, c, ro, junk, a, b}, patch, {b});
    // a updated, b protected-skipped, c updated (new tag),
    // ro refused read-only, junk refused, a duplicate skipped,
    // b duplicate skipped (duplicate judged before protected).
    check(report.updated == 2 && report.refused == 2
              && report.skipped == 3 && report.unchanged == 0,
          "report counts per-file outcomes");
    check(report.entries.size() == 7
              && report.entries[0].status
                     == QStringLiteral("updated")
              && report.entries[1].status
                     == QStringLiteral("skipped")
              && report.entries[1].reason.contains(
                     QStringLiteral("player"))
              && report.entries[3].status
                     == QStringLiteral("refused")
              && report.entries[3].reason.contains(
                     QStringLiteral("read-only"))
              && report.entries[5].reason.contains(
                     QStringLiteral("twice")),
          "entries carry status + verbatim reason in order");
    check(fieldsOf(a).title == QStringLiteral("One")
              && fieldsOf(a).artists
                     == QStringList{QStringLiteral("New Artist")}
              && fieldsOf(a).album
                     == QStringLiteral("New Album")
              && fieldsOf(a).genres
                     == QStringList{QStringLiteral("Rock")},
          "flagged fields applied, title kept per file");
    check(fieldsOf(b).artists
              == QStringList{QStringLiteral("Old Artist")},
          "protected (playing) file untouched");
    check(fieldsOf(c).artists
                  == QStringList{QStringLiteral("New Artist")}
              && fieldsOf(c).title.isEmpty(),
          "untagged file gains only the flagged fields");
    check(fieldsOf(ro).artists
                  == QStringList{QStringLiteral("Old Artist")}
              && QFileInfo(ro).lastModified().toMSecsSinceEpoch()
                     == roMtime,
          "read-only file refused and byte-untouched");
    check(BatchTags::summaryText(report)
              == QStringLiteral("2 updated · 2 refused · "
                                "3 skipped"),
          "summary text counts");

    // Re-applying the same patch: a/c unchanged, not rewritten.
    const qint64 aMtime =
        QFileInfo(a).lastModified().toMSecsSinceEpoch();
    const QByteArray aBytes = [&] {
        QFile f(a); f.open(QIODevice::ReadOnly); return f.readAll();
    }();
    const BatchTags::Report again =
        BatchTags::apply({a, c}, patch);
    check(again.unchanged == 2 && again.updated == 0,
          "same patch again = unchanged, no rewrite");
    check(QFileInfo(a).lastModified().toMSecsSinceEpoch() == aMtime
              && [&] { QFile f(a); f.open(QIODevice::ReadOnly);
                       return f.readAll() == aBytes; }(),
          "unchanged file mtime + bytes untouched");

    // Clearing a flagged field clears it everywhere it applies.
    BatchTags::Patch clear;
    clear.setGenres = true; // values.genres empty = clear
    const BatchTags::Report cleared =
        BatchTags::apply({a, c}, clear);
    check(cleared.updated == 2 && fieldsOf(a).genres.isEmpty()
              && fieldsOf(a).artists
                     == QStringList{QStringLiteral("New Artist")},
          "flagged-empty clears only that field");

    // Empty patch skips everything, states why.
    const BatchTags::Report none =
        BatchTags::apply({a}, BatchTags::Patch{});
    check(none.skipped == 1
              && none.entries[0].reason.contains(
                     QStringLiteral("No fields")),
          "empty patch skipped with reason");
    check(BatchTags::summaryText(BatchTags::Report{})
              == QStringLiteral("Nothing was changed."),
          "empty report summary");

    // merged() purity: unflagged kept, flagged replaced,
    // normalisation applied (whitespace/dupes).
    TagEditor::Fields cur;
    cur.title = QStringLiteral("Keep Me");
    cur.artists = {QStringLiteral("A")};
    BatchTags::Patch p2;
    p2.setArtists = true;
    p2.values.artists = {QStringLiteral(" B  B "),
                         QStringLiteral("B B")};
    const TagEditor::Fields m = BatchTags::merged(cur, p2);
    check(m.title == QStringLiteral("Keep Me")
              && m.artists == QStringList{QStringLiteral("B B")},
          "merged keeps unflagged, normalises flagged");


    // Date + track patch: flagged date/track apply to every
    // file, unflagged fields keep each file's own values, an
    // invalid value refuses per file, and a repeat is
    // unchanged (not rewritten).
    {
        BatchTags::Patch dp;
        dp.setDate = true;
        dp.values.date = QStringLiteral("1956-01-27");
        dp.setTrack = true;
        dp.values.track = QStringLiteral("/12");
        const BatchTags::Report dr = BatchTags::apply({a, b}, dp);
        check(dr.updated == 2 && dr.refused == 0
                  && fieldsOf(a).date
                         == QStringLiteral("1956-01-27")
                  && fieldsOf(b).track == QStringLiteral("/12")
                  && fieldsOf(a).title == QStringLiteral("One")
                  && fieldsOf(b).title == QStringLiteral("Two"),
              "batch date+track applied, titles kept");
        const BatchTags::Common dc = BatchTags::common({a, b});
        check(!dc.mixedDate && !dc.mixedTrack
                  && dc.fields.date
                         == QStringLiteral("1956-01-27")
                  && dc.fields.track == QStringLiteral("/12")
                  && dc.mixedTitle,
              "common date/track agree, title mixed");
        const qint64 mtime =
            QFileInfo(a).lastModified().toMSecsSinceEpoch();
        const BatchTags::Report dr2 = BatchTags::apply({a, b}, dp);
        check(dr2.unchanged == 2 && dr2.updated == 0
                  && QFileInfo(a).lastModified()
                             .toMSecsSinceEpoch() == mtime,
              "batch date+track repeat = unchanged, no rewrite");
        // One file's own track differs: mixed, prefilled empty.
        TagEditor::Fields bf = fieldsOf(b);
        bf.track = QStringLiteral("2/12");
        check(TagEditor::write(b, bf).ok, "single track set");
        const BatchTags::Common mc = BatchTags::common({a, b});
        check(mc.mixedTrack && mc.fields.track.isEmpty()
                  && !mc.mixedDate,
              "mixed track prefills empty, date still agreed");
        // Invalid date/track refuse per file, nothing changes.
        BatchTags::Patch bad;
        bad.setDate = true;
        bad.values.date = QStringLiteral("2021-02-29");
        const BatchTags::Report br = BatchTags::apply({a, b}, bad);
        check(br.refused == 2 && br.updated == 0
                  && br.entries[0].reason.contains(
                         QStringLiteral("not a date"))
                  && fieldsOf(a).date
                         == QStringLiteral("1956-01-27"),
              "invalid batch date refused per file");
        BatchTags::Patch badTrack;
        badTrack.setTrack = true;
        badTrack.values.track = QStringLiteral("13/12");
        const BatchTags::Report btr =
            BatchTags::apply({a}, badTrack);
        check(btr.refused == 1
                  && btr.entries[0].reason.contains(
                         QStringLiteral("not a track number")),
              "invalid batch track refused with reason");
        // Clearing flagged date/track clears everywhere.
        BatchTags::Patch clearDt;
        clearDt.setDate = true;
        clearDt.setTrack = true;
        const BatchTags::Report cr =
            BatchTags::apply({a, b}, clearDt);
        check(cr.updated == 2 && fieldsOf(a).date.isEmpty()
                  && fieldsOf(b).track.isEmpty()
                  && fieldsOf(a).title == QStringLiteral("One"),
              "batch clear date+track only");
    }

    // Real ffmpeg files across formats, when installed.
    const QString ffmpeg = QStandardPaths::findExecutable(
        QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) {
        std::printf("SKIP real ffmpeg batch (ffmpeg not installed)\n");
    } else {
        QStringList real;
        for (const QString& ext : {QStringLiteral("mp3"),
                                   QStringLiteral("flac"),
                                   QStringLiteral("m4a")}) {
            const QString path = d + QStringLiteral("real.")
                + ext;
            QProcess proc;
            // Host ffmpeg must not inherit a sysroot Qt's
            // LD_LIBRARY_PATH from the test binary.
            QProcessEnvironment env =
                QProcessEnvironment::systemEnvironment();
            env.remove(QStringLiteral("LD_LIBRARY_PATH"));
            env.remove(QStringLiteral("QT_PLUGIN_PATH"));
            proc.setProcessEnvironment(env);
            proc.start(ffmpeg, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-hide_banner"),
                QStringLiteral("-loglevel"),
                QStringLiteral("error"),
                QStringLiteral("-f"), QStringLiteral("lavfi"),
                QStringLiteral("-i"),
                QStringLiteral("sine=frequency=440:duration=1"),
                QStringLiteral("-metadata"),
                QStringLiteral("title=Real ") + ext,
                QStringLiteral("-metadata"),
                QStringLiteral("artist=Before"),
                QStringLiteral("-y"), path});
            const bool ok = proc.waitForFinished(60000)
                && proc.exitCode() == 0
                && QFileInfo(path).size() > 0;
            check(ok, qPrintable(
                      QStringLiteral("real .%1 generated").arg(ext)));
            if (ok) real << path;
        }
        BatchTags::Patch rp;
        rp.setArtists = true;
        rp.values.artists = {QStringLiteral("After")};
        rp.setAlbum = true;
        rp.values.album = QStringLiteral("Batch Album");
        rp.setDate = true;
        rp.values.date = QStringLiteral("1956-01-27");
        rp.setTrack = true;
        rp.values.track = QStringLiteral("3/12");
        const BatchTags::Report rr = BatchTags::apply(real, rp);
        check(rr.updated == real.size() && rr.refused == 0,
              "real mp3/flac/m4a batch-retagged");
        bool titlesKept = true;
        for (const QString& path : real) {
            const TagEditor::Fields f = fieldsOf(path);
            titlesKept = titlesKept
                && f.artists
                       == QStringList{QStringLiteral("After")}
                && f.album == QStringLiteral("Batch Album")
                && f.date == QStringLiteral("1956-01-27")
                && f.track == QStringLiteral("3/12")
                && f.title.startsWith(QStringLiteral("Real "));
        }
        check(titlesKept,
              "real files: artist/album/date/track set, "
              "titles kept");
    }

    std::printf(failures ? "BATCHTAGS TEST FAILURES: %d\n"
                         : "BATCHTAGS TEST OK\n", failures);
    return failures ? 1 : 0;
}
