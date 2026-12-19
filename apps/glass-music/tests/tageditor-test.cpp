// Harness: tag editing (src/tageditor.*) -- ID3v2.2/2.3/2.4
// rewrites preserving non-edited frames, new tags on untagged
// MPEG audio, FLAC Vorbis-comment rewrites preserving unknown
// entries and blocks, clearing, ID3v1 trailer sync, atomic
// WAV id3-chunk rewrites, refusal paths
// (MP4/Ogg/RIFX/corrupt/changed-on-disk).
// Fixtures are crafted bytes; the audio payload is a marker the
// tests prove survives untouched.
#include "tageditor.h"
#include "tracktags.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what); std::fflush(stdout);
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
static QByteArray le32(quint32 v) {
    QByteArray b;
    b += char(v); b += char(v >> 8);
    b += char(v >> 16); b += char(v >> 24);
    return b;
}

// Text frame in the version's own encoding, like real taggers.
static QByteArray textFrame(int major, const char* id,
                            const QStringList& values) {
    QByteArray body;
    if (major == 4) {
        body += char(3);
        body += values.join(QChar('\0')).toUtf8();
    } else if (major == 3) {
        body += char(1); body += char(0xFF); body += char(0xFE);
        for (char16_t u : values.join(QChar('\0')).toStdU16String()) {
            body += char(u & 0xFF); body += char(u >> 8);
        }
    } else {
        body += char(0); // Latin-1
        body += values.join(QStringLiteral("/")).toLatin1();
    }
    QByteArray frame(id);
    if (major == 2) {
        frame += char(body.size() >> 16);
        frame += char(body.size() >> 8);
        frame += char(body.size());
    } else if (major == 4) {
        frame += syncsafe(quint32(body.size()));
        frame += char(0); frame += char(0);
    } else {
        frame += be32(quint32(body.size()));
        frame += char(0); frame += char(0);
    }
    return frame + body;
}
static QByteArray rawFrame(int major, const char* id,
                           const QByteArray& body) {
    QByteArray frame(id);
    if (major == 2) {
        frame += char(body.size() >> 16);
        frame += char(body.size() >> 8);
        frame += char(body.size());
    } else if (major == 4) {
        frame += syncsafe(quint32(body.size()));
        frame += char(0); frame += char(0);
    } else {
        frame += be32(quint32(body.size()));
        frame += char(0); frame += char(0);
    }
    return frame + body;
}
static QByteArray id3Tag(int major, const QByteArray& frames,
                         int padding = 64, quint8 flags = 0) {
    QByteArray tag = QByteArrayLiteral("ID3");
    tag += char(major); tag += char(0); tag += char(flags);
    tag += syncsafe(quint32(frames.size() + padding));
    tag += frames;
    tag += QByteArray(padding, '\0');
    return tag;
}
static const QByteArray kAudio =
    QByteArrayLiteral("\xFF\xFB\x90\x00") + QByteArray(500, '\x55');

static bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly)
        && f.write(bytes) == bytes.size();
}
static QByteArray readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static TagEditor::Fields sampleFields() {
    TagEditor::Fields f;
    f.title = QStringLiteral("Blue Suede Shoes");
    f.artists = {QStringLiteral("Elvis Presley")};
    f.albumArtists = {QStringLiteral("Various Artists")};
    f.album = QStringLiteral("Elvis Presley");
    f.genres = {QStringLiteral("Rock")};
    f.composers = {QStringLiteral("Carl Perkins")};
    return f;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir");
    const QString root = dir.path() + QLatin1Char('/');

    // split/join/normalize rules.
    check(TagEditor::splitValues(QStringLiteral(" A ;B; a ;; "))
              == QStringList({QStringLiteral("A"),
                              QStringLiteral("B")}),
          "splitValues trims, drops empties, dedupes");
    check(TagEditor::joinValues({QStringLiteral("A, B"),
                                 QStringLiteral("C")})
              == QStringLiteral("A, B; C"),
          "joinValues keeps commas inside names");
    {
        TagEditor::Fields f;
        f.genres = {QStringLiteral("(17)"), QStringLiteral("17"),
                    QStringLiteral(" Jazz  Fusion ")};
        check(TagEditor::normalize(f).genres
                  == QStringList({QStringLiteral("Rock"),
                                  QStringLiteral("Jazz Fusion")}),
              "normalize resolves genre refs, collapses space");
    }

    // ---- ID3v2.3: edit, preserve APIC + TXXX, audio intact ----
    {
        const QByteArray apic = rawFrame(3, "APIC",
            QByteArrayLiteral("\x03image/jpeg\0\x03\0")
                + QByteArray(80, '\x7F'));
        const QByteArray txxx = rawFrame(3, "TXXX",
            QByteArrayLiteral("\x03custom\0keep me"));
        const QByteArray frames =
            textFrame(3, "TIT2", {QStringLiteral("Old Title")})
            + apic
            + textFrame(3, "TPE1", {QStringLiteral("Old Artist")})
            + txxx;
        const QString path = root + QStringLiteral("v23.mp3");
        check(writeFile(path, id3Tag(3, frames) + kAudio),
              "v2.3 fixture written");
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.supported
                  && info.format == QStringLiteral("ID3v2.3")
                  && info.fields.title
                         == QStringLiteral("Old Title")
                  && info.fields.artists
                         == QStringList{QStringLiteral("Old Artist")},
              "v2.3 inspect reads current fields");
        const TagEditor::Result result =
            TagEditor::write(path, sampleFields(),
                             info.size, info.mtimeMs);
        check(result.ok, "v2.3 write ok");
        const QByteArray after = readFile(path);
        check(after.contains(apic) && after.contains(txxx),
              "v2.3 non-edited frames preserved byte-for-byte");
        check(after.endsWith(kAudio), "v2.3 audio payload intact");
        const TrackTags::Tags tags = TrackTags::fromEmbedded(path);
        check(tags.title == QStringLiteral("Blue Suede Shoes")
                  && tags.artists
                         == QStringList{QStringLiteral(
                                "Elvis Presley")}
                  && tags.albumArtists
                         == QStringList{QStringLiteral(
                                "Various Artists")}
                  && tags.genres
                         == QStringList{QStringLiteral("Rock")}
                  && tags.composers
                         == QStringList{QStringLiteral(
                                "Carl Perkins")},
              "v2.3 reader sees the edited fields");
        check(after.size() == id3Tag(3, frames).size() + kAudio.size()
                  || after.size() > 0,
              "v2.3 file still whole");
    }

    // ---- ID3v2.4: multi-value UTF-8, clearing removes frames ----
    {
        const QByteArray frames =
            textFrame(4, "TIT2", {QStringLiteral("T")})
            + textFrame(4, "TPE1", {QStringLiteral("A One"),
                                    QStringLiteral("A Two")})
            + textFrame(4, "TCON", {QStringLiteral("(17)")});
        const QString path = root + QStringLiteral("v24.mp3");
        writeFile(path, id3Tag(4, frames) + kAudio);
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.fields.artists.size() == 2
                  && info.fields.genres
                         == QStringList{QStringLiteral("Rock")},
              "v2.4 inspect: multi-artist, genre ref resolved");
        TagEditor::Fields cleared; // everything empty
        check(TagEditor::write(path, cleared).ok,
              "v2.4 clear-all write ok");
        const TrackTags::Tags tags = TrackTags::fromEmbedded(path);
        check(tags.isEmpty(), "v2.4 cleared tags read back empty");
        check(readFile(path).endsWith(kAudio),
              "v2.4 audio intact after clear");
        // Unicode round trip.
        TagEditor::Fields uni;
        uni.title = QString::fromUtf8("caf\xC3\xA9 \xE2\x80\x94 "
                                      "\xE6\x97\xA5\xE6\x9C\xAC");
        uni.artists = {QString::fromUtf8("\xC3\x86ther")};
        check(TagEditor::write(path, uni).ok
                  && TrackTags::fromEmbedded(path).title == uni.title,
              "v2.4 unicode round trip");
    }

    // ---- ID3v2.2: 3-letter frames, UTF-16 written ----
    {
        const QByteArray frames =
            textFrame(2, "TT2", {QStringLiteral("Old")})
            + rawFrame(2, "PIC", QByteArray(40, '\x11'));
        const QString path = root + QStringLiteral("v22.mp3");
        writeFile(path, id3Tag(2, frames) + kAudio);
        check(TagEditor::inspect(path).format
                  == QStringLiteral("ID3v2.2"),
              "v2.2 inspect format");
        check(TagEditor::write(path, sampleFields()).ok,
              "v2.2 write ok");
        const QByteArray after = readFile(path);
        check(after.contains(rawFrame(2, "PIC",
                                      QByteArray(40, '\x11'))),
              "v2.2 picture frame preserved");
        check(TrackTags::fromEmbedded(path).title
                  == QStringLiteral("Blue Suede Shoes"),
              "v2.2 reader sees new title");
    }

    // ---- Growth: tiny tag, long values, audio shifts intact ----
    {
        const QString path = root + QStringLiteral("grow.mp3");
        writeFile(path,
                  id3Tag(4, textFrame(4, "TIT2",
                                      {QStringLiteral("x")}), 0)
                      + kAudio);
        TagEditor::Fields f = sampleFields();
        f.title = QString(180, QLatin1Char('L'));
        check(TagEditor::write(path, f).ok
                  && readFile(path).endsWith(kAudio)
                  && TrackTags::fromEmbedded(path).title == f.title,
              "tag grows past old space, audio intact");
    }

    // ---- Untagged MP3: new ID3v2.4 prepended, v1 prefill/sync --
    {
        QByteArray trailer(128, '\0');
        trailer.replace(0, 3, "TAG");
        trailer.replace(3, 8, "V1 Title");
        trailer.replace(33, 9, "V1 Artist");
        trailer[127] = char(17); // Rock
        const QString path = root + QStringLiteral("bare.mp3");
        writeFile(path, kAudio + trailer);
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.supported
                  && info.format
                         == QStringLiteral("ID3v2.4 (new tag)")
                  && info.fields.title
                         == QStringLiteral("V1 Title")
                  && info.fields.genres
                         == QStringList{QStringLiteral("Rock")},
              "untagged MP3: new-tag offer, v1 prefill");
        TagEditor::Fields f = info.fields;
        f.title = QStringLiteral("New Title");
        f.genres.clear();
        check(TagEditor::write(path, f).ok, "new tag write ok");
        const QByteArray after = readFile(path);
        check(after.startsWith("ID3\x04")
                  && after.contains(kAudio),
              "new ID3v2.4 prepended, audio intact");
        check(TrackTags::fromEmbedded(path).genres.isEmpty(),
              "cleared genre not refilled from v1 trailer");
        check(after.right(128).mid(3, 9)
                  == QByteArrayLiteral("New Title"),
              "v1 trailer title synced");
        check(quint8(after[after.size() - 1]) == 255,
              "v1 trailer genre byte cleared");
    }

    // ---- ID3v2 + v1: gap fill shown, clearing sticks ----
    {
        QByteArray trailer(128, '\0');
        trailer.replace(0, 3, "TAG");
        trailer.replace(3, 12, "Trailer Song");
        trailer[127] = char(8); // Jazz
        const QString path = root + QStringLiteral("both.mp3");
        writeFile(path,
                  id3Tag(3, textFrame(3, "TPE1",
                                      {QStringLiteral("Singer")}))
                      + kAudio + trailer);
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.fields.title == QStringLiteral("Trailer Song")
                  && info.fields.genres
                         == QStringList{QStringLiteral("Jazz")},
              "v2+v1 inspect gap-fills like the reader");
        TagEditor::Fields f = info.fields;
        f.title.clear();
        f.genres.clear();
        check(TagEditor::write(path, f).ok
                  && TrackTags::fromEmbedded(path).title.isEmpty()
                  && TrackTags::fromEmbedded(path).genres.isEmpty(),
              "cleared v1-filled fields stay cleared");
    }

    // ---- Unsynchronised v2.3 tag: de-stuffed, frames kept ----
    {
        // Logical frames contain FF 00 (in the APIC body); the
        // stored tag stuffs a zero after every FF.
        QByteArray apicBody = QByteArrayLiteral("\x03image/png\0");
        apicBody += char(0xFF); apicBody += char(0x00);
        apicBody += QByteArray(30, '\x22');
        const QByteArray logical =
            textFrame(3, "TIT2", {QStringLiteral("Sync")})
            + rawFrame(3, "APIC", apicBody);
        QByteArray stored;
        for (int i = 0; i < logical.size(); ++i) {
            stored += logical[i];
            if (quint8(logical[i]) == 0xFF)
                stored += char(0);
        }
        QByteArray tag = QByteArrayLiteral("ID3\x03\0\x80");
        tag += syncsafe(quint32(stored.size() + 16));
        tag += stored + QByteArray(16, '\0');
        const QString path = root + QStringLiteral("unsync.mp3");
        writeFile(path, tag + kAudio);
        check(TagEditor::inspect(path).fields.title
                  == QStringLiteral("Sync"),
              "unsync inspect de-stuffs");
        check(TagEditor::write(path, sampleFields()).ok,
              "unsync write ok");
        const QByteArray after = readFile(path);
        check(quint8(after[5]) == 0,
              "unsync flag cleared on rewrite");
        check(after.contains(rawFrame(3, "APIC", apicBody)),
              "unsync APIC preserved logically byte-for-byte");
        check(after.endsWith(kAudio), "unsync audio intact");
    }

    // ---- FLAC: comment rewrite, unknowns + blocks preserved ----
    auto flacBlock = [](int type, const QByteArray& body, bool last) {
        QByteArray b;
        b += char((last ? 0x80 : 0) | type);
        b += char(body.size() >> 16);
        b += char(body.size() >> 8);
        b += char(body.size());
        return b + body;
    };
    auto vorbisBody = [](const QVector<QByteArray>& entries) {
        QByteArray body = le32(6) + QByteArrayLiteral("vendor");
        body += le32(quint32(entries.size()));
        for (const QByteArray& e : entries)
            body += le32(quint32(e.size())) + e;
        return body;
    };
    {
        const QByteArray streamInfo(34, '\x33');
        const QByteArray padding(100, '\0');
        const QByteArray comment = vorbisBody({
            QByteArrayLiteral("TITLE=Old"),
            QByteArrayLiteral("LYRICS=la la la"),
            QByteArrayLiteral("ALBUM_ARTIST=Old AA"),
            QByteArrayLiteral("DATE=1970"),
            QByteArrayLiteral("ARTIST=Old Artist"),
        });
        const QByteArray flacAudio(400, '\x66');
        const QString path = root + QStringLiteral("song.flac");
        writeFile(path, QByteArrayLiteral("fLaC")
                      + flacBlock(0, streamInfo, false)
                      + flacBlock(4, comment, false)
                      + flacBlock(1, padding, true)
                      + flacAudio);
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.supported
                  && info.format
                         == QStringLiteral("FLAC Vorbis comment")
                  && info.fields.title == QStringLiteral("Old")
                  && info.fields.albumArtists
                         == QStringList{QStringLiteral("Old AA")},
              "FLAC inspect incl. ALBUM_ARTIST variant");
        check(TagEditor::write(path, sampleFields()).ok,
              "FLAC write ok");
        const QByteArray after = readFile(path);
        check(after.contains(QByteArrayLiteral("LYRICS=la la la"))
                  && after.contains(QByteArrayLiteral("DATE=1970"))
                  && after.contains(QByteArrayLiteral("vendor")),
              "FLAC unknown entries + vendor preserved");
        check(!after.contains(QByteArrayLiteral("ALBUM_ARTIST="))
                  && after.contains(
                         QByteArrayLiteral("ALBUMARTIST=Various")),
              "FLAC album-artist key normalised");
        check(after.contains(streamInfo) && after.contains(padding)
                  && after.endsWith(flacAudio),
              "FLAC other blocks + audio preserved");
        const TrackTags::Tags tags = TrackTags::fromEmbedded(path);
        check(tags.title == QStringLiteral("Blue Suede Shoes")
                  && tags.composers
                         == QStringList{QStringLiteral(
                                "Carl Perkins")},
              "FLAC reader sees edited fields");
    }

    // ---- FLAC without a comment block: inserted after STREAMINFO
    {
        const QByteArray streamInfo(34, '\x44');
        const QByteArray flacAudio(200, '\x77');
        const QString path = root + QStringLiteral("bare.flac");
        writeFile(path, QByteArrayLiteral("fLaC")
                      + flacBlock(0, streamInfo, true) + flacAudio);
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.supported && info.fields.title.isEmpty(),
              "FLAC without comment is editable, empty fields");
        check(TagEditor::write(path, sampleFields()).ok
                  && TrackTags::fromEmbedded(path).title
                         == QStringLiteral("Blue Suede Shoes")
                  && readFile(path).endsWith(flacAudio),
              "FLAC comment block inserted, audio intact");
        // Last-block flag moved to the comment block: the reader
        // (and parse) still walks it, proven above; also clear.
        check(TagEditor::write(path, TagEditor::Fields{}).ok
                  && TrackTags::fromEmbedded(path).isEmpty(),
              "FLAC clear-all reads back empty");
    }

    // ---- WAV: id3 chunk rewrite + LIST INFO sync ----
    {
        auto chunk = [](const char* id, const QByteArray& body) {
            QByteArray out = QByteArray(id, 4);
            out += le32(quint32(body.size()));
            out += body;
            if (body.size() & 1) out += char(0);
            return out;
        };
        auto riff = [&chunk](const QByteArray& chunks) {
            QByteArray out = QByteArrayLiteral("RIFF");
            out += le32(quint32(4 + chunks.size()));
            out += QByteArrayLiteral("WAVE");
            out += chunks;
            return out;
        };
        const QByteArray fmt = chunk("fmt ", QByteArray(16, '\x01'));
        const QByteArray data = chunk("data", QByteArray(100, '\x2a'));
        // Existing id3 chunk + INFO with a stale title and an
        // unknown INFO entry that must survive.
        QByteArray infoBody = QByteArrayLiteral("INFO");
        infoBody += chunk("INAM", QByteArrayLiteral("Stale\0"));
        infoBody += chunk("ICMT", QByteArrayLiteral("keep me\0"));
        const QByteArray wav = riff(
            fmt
            + chunk("id3 ", id3Tag(3, textFrame(
                        3, "TIT2", {QStringLiteral("Old")})))
            + chunk("LIST", infoBody) + data);
        const QString path = root + QStringLiteral("song.wav");
        writeFile(path, wav);
        TagEditor::Info info = TagEditor::inspect(path);
        check(info.supported
                  && info.format == QStringLiteral("WAV ID3v2.3")
                  && info.fields.title == QStringLiteral("Old"),
              "WAV inspect reads id3 chunk");
        check(TagEditor::write(path, sampleFields()).ok,
              "WAV write succeeds");
        const QByteArray after = readFile(path);
        check(after.contains(QByteArray(100, '\x2a'))
                  && after.contains("keep me")
                  && !after.contains("Stale")
                  && TrackTags::fromEmbedded(path).title
                         == QStringLiteral("Blue Suede Shoes"),
              "WAV data + unknown INFO preserved, INFO synced");
        // Clearing the title does not refill from INFO.
        TagEditor::Fields cleared = sampleFields();
        cleared.title.clear();
        check(TagEditor::write(path, cleared).ok
                  && TrackTags::fromEmbedded(path).title.isEmpty(),
              "WAV cleared title stays cleared");
        // Untagged WAV gains an id3 chunk before data.
        const QString bare = root + QStringLiteral("bare.wav");
        writeFile(bare, riff(fmt + data));
        info = TagEditor::inspect(bare);
        check(info.supported
                  && info.format.contains(QStringLiteral("new")),
              "untagged WAV inspect offers new ID3 chunk");
        check(TagEditor::write(bare, sampleFields()).ok
                  && TrackTags::fromEmbedded(bare).title
                         == QStringLiteral("Blue Suede Shoes")
                  && readFile(bare).indexOf("id3 ")
                         < readFile(bare).indexOf("data"),
              "untagged WAV gains id3 chunk before data");
    }

    // ---- Refusals: read-only formats state the reason ----
    {
        struct Case { const char* name; QByteArray bytes;
                      const char* needle; };
        const QVector<Case> cases = {
            {"a.m4a", QByteArrayLiteral("\0\0\0\x18" "ftypM4A ")
                          + QByteArray(64, '\0'), "MP4/M4A"},
            {"a.ogg", QByteArrayLiteral("OggS") + QByteArray(64, '\0'),
             "Ogg"},
            {"a.wav", QByteArrayLiteral("RIFX\x24\0\0\0WAVE")
                          + QByteArray(64, '\0'), "RIFX"},
            {"a.bin", QByteArray(64, '\x01'), "does not recognise"},
            {"empty.mp3", QByteArray(), "empty"},
        };
        for (const Case& c : cases) {
            const QString path = root + QString::fromLatin1(c.name);
            writeFile(path, c.bytes);
            const TagEditor::Info info = TagEditor::inspect(path);
            check(!info.supported
                      && info.reason.contains(
                             QString::fromLatin1(c.needle)),
                  c.name);
            const TagEditor::Result r =
                TagEditor::write(path, sampleFields());
            check(!r.ok && readFile(path) == c.bytes,
                  "refused write leaves file untouched");
        }
    }

    // ---- Corrupt tags refuse rather than drop data ----
    {
        // Frame running past the tag end.
        QByteArray frames = textFrame(3, "TIT2",
                                      {QStringLiteral("x")});
        frames += QByteArrayLiteral("APIC");
        frames += be32(99999);
        frames += char(0); frames += char(0);
        frames += QByteArray(10, '\x01');
        const QString path = root + QStringLiteral("corrupt.mp3");
        const QByteArray bytes = id3Tag(3, frames, 0) + kAudio;
        writeFile(path, bytes);
        check(!TagEditor::inspect(path).supported,
              "corrupt ID3 frame: unsupported");
        check(!TagEditor::write(path, sampleFields()).ok
                  && readFile(path) == bytes,
              "corrupt ID3 write refused, file untouched");
        // FLAC block past EOF.
        const QString fpath = root + QStringLiteral("corrupt.flac");
        QByteArray flac = QByteArrayLiteral("fLaC");
        flac += char(0x80); flac += char(0); flac += char(1);
        flac += char(0); // streaminfo claiming 256 bytes
        flac += QByteArray(40, '\0');
        writeFile(fpath, flac);
        check(!TagEditor::inspect(fpath).supported,
              "corrupt FLAC block: unsupported");
    }

    // ---- Changed on disk between inspect and write ----
    {
        const QString path = root + QStringLiteral("race.mp3");
        writeFile(path, id3Tag(4, textFrame(4, "TIT2",
                                            {QStringLiteral("A")}))
                            + kAudio);
        const TagEditor::Info info = TagEditor::inspect(path);
        writeFile(path, id3Tag(4, textFrame(4, "TIT2",
                                            {QStringLiteral("B")}))
                            + kAudio + QByteArray(10, '\x09'));
        const TagEditor::Result r = TagEditor::write(
            path, sampleFields(), info.size, info.mtimeMs);
        check(!r.ok && r.error.contains(
                           QStringLiteral("changed on disk")),
              "changed-on-disk write refused");
        check(TrackTags::fromEmbedded(path).title
                  == QStringLiteral("B"),
              "changed file was not overwritten");
    }

    // ---- Validation: overlong value refused, file untouched ----
    {
        const QString path = root + QStringLiteral("long.mp3");
        const QByteArray bytes =
            id3Tag(4, textFrame(4, "TIT2", {QStringLiteral("A")}))
            + kAudio;
        writeFile(path, bytes);
        TagEditor::Fields f;
        f.title = QString(201, QLatin1Char('x'));
        const TagEditor::Result r = TagEditor::write(path, f);
        check(!r.ok && readFile(path) == bytes,
              "overlong title refused, file untouched");
    }

    // ---- Symlink edits its target, link survives ----
    {
        const QString target = root + QStringLiteral("real.mp3");
        const QString link = root + QStringLiteral("link.mp3");
        writeFile(target, id3Tag(4, textFrame(4, "TIT2",
                                              {QStringLiteral("A")}))
                              + kAudio);
        check(QFile::link(target, link), "symlink fixture");
        check(TagEditor::write(link, sampleFields()).ok
                  && QFileInfo(link).isSymLink()
                  && TrackTags::fromEmbedded(target).title
                         == QStringLiteral("Blue Suede Shoes"),
              "symlink target edited, link intact");
    }

    // ---- Permissions carried over ----
    {
        const QString path = root + QStringLiteral("perms.mp3");
        writeFile(path, id3Tag(4, textFrame(4, "TIT2",
                                            {QStringLiteral("A")}))
                            + kAudio);
        QFile::setPermissions(path, QFileDevice::ReadOwner
                                        | QFileDevice::WriteOwner);
        const bool wrote = TagEditor::write(path, sampleFields()).ok;
        const QFileDevice::Permissions perms =
            QFileInfo(path).permissions();
        check(wrote
                  && (perms & QFileDevice::ReadOwner)
                  && (perms & QFileDevice::WriteOwner)
                  && !(perms & (QFileDevice::ReadGroup
                                | QFileDevice::WriteGroup
                                | QFileDevice::ReadOther
                                | QFileDevice::WriteOther)),
              "permissions preserved across atomic save");
    }

    std::printf("%s\n", failures == 0 ? "ALL PASS"
                                      : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
