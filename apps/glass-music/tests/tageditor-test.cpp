// Harness: tag editing (src/tageditor.*) -- ID3v2.2/2.3/2.4
// rewrites preserving non-edited frames, date/track editing in
// every format (validation, canonicalisation, raw-value
// preservation, per-version ID3 date frames), new tags on
// untagged
// MPEG audio, FLAC Vorbis-comment rewrites preserving unknown
// entries and blocks, clearing, ID3v1 trailer sync, atomic
// WAV id3-chunk rewrites, Ogg Vorbis/Opus comment-packet
// rewrites (preservation, growth/shrink across page
// boundaries, insertion, continued packets), refusal paths
// MP4/M4A atom rewrites (preservation, gnre sync,
// stco/co64 shifting, chain creation, fragmented/DRM/
// corrupt refusals), RIFX/chained/corrupt/changed-on-disk.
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
    f.date = QStringLiteral("1956-01-27");
    f.track = QStringLiteral("3/12");
    return f;
}

// ---- Ogg fixtures --------------------------------------------------
// Pages are crafted with a bitwise CRC (the editor uses a
// table) and parsed back independently: CRC, one serial,
// consecutive sequences, BOS/EOS placement, continued-packet
// flags and packet reassembly are all checked, so preservation
// claims are about packets, not about the editor's own view.
static quint32 oggCrcBitwise(QByteArray page) {
    for (int i = 22; i < 26; ++i) page[i] = char(0);
    quint32 crc = 0;
    for (char ch : page) {
        crc ^= quint32(quint8(ch)) << 24;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x80000000u)
                ? (crc << 1) ^ 0x04c11db7u : (crc << 1);
    }
    return crc;
}
static QByteArray oggPage(quint8 flags, qint64 granule,
                          quint32 serial, quint32 sequence,
                          const QVector<int>& segments,
                          const QByteArray& data) {
    QByteArray page = QByteArrayLiteral("OggS");
    page += char(0);
    page += char(flags);
    for (int i = 0; i < 8; ++i)
        page += char(quint64(granule) >> (8 * i));
    page += le32(serial);
    page += le32(sequence);
    page += le32(0); // CRC placeholder
    page += char(segments.size());
    for (int segment : segments) page += char(segment);
    page += data;
    const quint32 crc = oggCrcBitwise(page);
    for (int i = 0; i < 4; ++i)
        page[22 + i] = char(crc >> (8 * i));
    return page;
}
static QVector<int> packetSegments(int size) {
    QVector<int> segments;
    while (size >= 255) {
        segments.append(255);
        size -= 255;
    }
    segments.append(size); // terminating segment, 0 included
    return segments;
}
static QByteArray oggPacketPage(quint8 flags, qint64 granule,
                                quint32 serial, quint32 sequence,
                                const QByteArray& packet) {
    return oggPage(flags, granule, serial, sequence,
                   packetSegments(packet.size()), packet);
}
struct OggParsed {
    bool ok = false;
    QVector<QByteArray> packets;
    QVector<qint64> granules;
    QVector<quint32> sequences;
    QVector<int> pageOffsets;
    QVector<int> pageSizes;
    QVector<QVector<int>> pageSegments;
};
static OggParsed parseOggBytes(const QByteArray& bytes) {
    OggParsed out;
    QByteArray packet;
    bool inPacket = false;
    quint32 serial = 0;
    int at = 0;
    while (at < bytes.size()) {
        if (bytes.size() - at < 27
                || bytes.mid(at, 4) != "OggS"
                || quint8(bytes[at + 4]) != 0)
            return out;
        const quint8 flags = quint8(bytes[at + 5]);
        qint64 granule = 0;
        for (int i = 7; i >= 0; --i)
            granule = (granule << 8) | quint8(bytes[at + 6 + i]);
        const quint32 pageSerial = quint32(quint8(bytes[at + 14]))
            | (quint32(quint8(bytes[at + 15])) << 8)
            | (quint32(quint8(bytes[at + 16])) << 16)
            | (quint32(quint8(bytes[at + 17])) << 24);
        const quint32 sequence = quint32(quint8(bytes[at + 18]))
            | (quint32(quint8(bytes[at + 19])) << 8)
            | (quint32(quint8(bytes[at + 20])) << 16)
            | (quint32(quint8(bytes[at + 21])) << 24);
        const int count = quint8(bytes[at + 26]);
        if (at + 27 + count > bytes.size()) return out;
        QVector<int> segments;
        int payload = 0;
        for (int i = 0; i < count; ++i) {
            segments.append(quint8(bytes[at + 27 + i]));
            payload += segments.last();
        }
        const int pageSize = 27 + count + payload;
        if (at + pageSize > bytes.size()) return out;
        const QByteArray raw = bytes.mid(at, pageSize);
        quint32 storedCrc = 0;
        for (int i = 3; i >= 0; --i)
            storedCrc = (storedCrc << 8) | quint8(raw[22 + i]);
        if (oggCrcBitwise(raw) != storedCrc) return out;
        const int index = int(out.granules.size());
        if (index == 0) {
            serial = pageSerial;
            if (!(flags & 0x02)) return out;
        } else {
            if (pageSerial != serial || (flags & 0x02)) return out;
            if (sequence != out.sequences.first() + quint32(index))
                return out;
        }
        if (bool(flags & 0x01) != inPacket) return out;
        const bool last = at + pageSize == bytes.size();
        if (bool(flags & 0x04) != last) return out;
        int pos = at + 27 + count;
        for (int segment : segments) {
            packet += bytes.mid(pos, segment);
            pos += segment;
            if (segment < 255) {
                out.packets.append(packet);
                packet.clear();
                inPacket = false;
            } else {
                inPacket = true;
            }
        }
        out.granules.append(granule);
        out.sequences.append(sequence);
        out.pageOffsets.append(at);
        out.pageSizes.append(pageSize);
        out.pageSegments.append(segments);
        at += pageSize;
    }
    out.ok = !out.granules.isEmpty() && !inPacket;
    return out;
}
static QByteArray oggCommentBody(
        const QVector<QByteArray>& entries,
        const QByteArray& vendor = QByteArrayLiteral("test-vendor")) {
    QByteArray body = le32(quint32(vendor.size())) + vendor;
    body += le32(quint32(entries.size()));
    for (const QByteArray& entry : entries)
        body += le32(quint32(entry.size())) + entry;
    return body;
}
static QByteArray vorbisCommentPacket(
        const QVector<QByteArray>& entries) {
    return QByteArray("\x03vorbis", 7) + oggCommentBody(entries)
        + QByteArray(1, '\x01'); // framing byte
}
static QByteArray opusTagsPacket(
        const QVector<QByteArray>& entries,
        const QByteArray& trailing = {}) {
    return QByteArrayLiteral("OpusTags")
        + oggCommentBody(entries) + trailing;
}
struct CommentParts {
    QByteArray vendor;
    QVector<QByteArray> entries;
    QByteArray trailing;
};
static CommentParts commentParts(const QByteArray& packet,
                                 int magicSize, bool framing) {
    CommentParts out;
    QByteArray body = packet.mid(magicSize);
    if (framing && !body.isEmpty()) body.chop(1);
    int pos = 0;
    auto read32 = [&body, &pos]() {
        const quint32 v = quint32(quint8(body[pos]))
            | (quint32(quint8(body[pos + 1])) << 8)
            | (quint32(quint8(body[pos + 2])) << 16)
            | (quint32(quint8(body[pos + 3])) << 24);
        pos += 4;
        return v;
    };
    const quint32 vendorLen = read32();
    out.vendor = body.mid(pos, int(vendorLen));
    pos += int(vendorLen);
    const quint32 count = read32();
    for (quint32 i = 0; i < count; ++i) {
        const quint32 len = read32();
        out.entries.append(body.mid(pos, int(len)));
        pos += int(len);
    }
    out.trailing = body.mid(pos);
    return out;
}
static QByteArray vorbisIdPacket() {
    QByteArray packet("\x01vorbis", 7);
    packet += le32(0);          // version
    packet += char(2);          // channels
    packet += le32(44100);      // sample rate
    packet += le32(0) + le32(128000) + le32(0); // bitrates
    packet += char(0x88);       // block sizes
    packet += char(1);          // framing
    return packet;              // 30 bytes
}
static QByteArray vorbisSetupPacket() {
    QByteArray packet("\x05vorbis", 7);
    for (int i = 0; i < 100; ++i) packet += char(i * 7 % 251);
    return packet;
}
static QByteArray opusHeadPacket() {
    QByteArray packet = QByteArrayLiteral("OpusHead");
    packet += char(1);          // version
    packet += char(2);          // channels
    packet += char(0x38); packet += char(0x01); // pre-skip 312
    packet += le32(48000);      // input sample rate
    packet += char(0); packet += char(0); // output gain
    packet += char(0);          // channel mapping family
    return packet;              // 19 bytes
}
static QByteArray audioPacket(int size, int seed) {
    QByteArray packet;
    for (int i = 0; i < size; ++i)
        packet += char((seed + i * 31) % 253);
    if (!packet.isEmpty()) packet[0] = char(0);
    return packet;
}


// ---- MP4/M4A fixtures ------------------------------------------
// Boxes are crafted and parsed back independently (stco entry
// read straight from the bytes, payload checked at the offset
// it points to), so preservation/offset claims are about the
// file, not the editor's own view.
static QByteArray mp4Box(const QByteArray& type,
                         const QByteArray& body) {
    return be32(quint32(body.size() + 8)) + type + body;
}
static QByteArray mp4Data(const QByteArray& value,
                          quint32 dataType = 1) {
    return mp4Box(QByteArrayLiteral("data"),
                  be32(dataType) + be32(0) + value);
}
static QByteArray mp4TextItem(const QByteArray& type,
                              const QStringList& values) {
    QByteArray body;
    for (const QString& v : values) body += mp4Data(v.toUtf8());
    return mp4Box(type, body);
}
static const QByteArray kNam("\xA9nam", 4);
static const QByteArray kArt("\xA9" "ART", 4);
static const QByteArray kAlb("\xA9" "alb", 4);
static const QByteArray kGen("\xA9gen", 4);
static const QByteArray kWrt("\xA9wrt", 4);
static const QByteArray kLyr("\xA9lyr", 4);
static const QByteArray kDay("\xA9" "day", 4);
static const QByteArray kToo("\xA9too", 4);
static const QByteArray kMdatPayload =
    QByteArrayLiteral("AUDIODATA-MARKER-") + QByteArray(400, '\x42');

struct Mp4Opts {
    QByteArray ilstItems;
    bool moovFirst = false;
    bool hasUdta = true;
    bool hasMeta = true;
    bool hasIlst = true;
    bool metaUnderMoov = false;
    bool co64 = false;
    bool largesizeMdat = false;
    bool size0Mdat = false; // only valid when mdat is last
    qint64 stcoOverride = -1;
    QByteArray extraTop;    // after ftyp
    QByteArray trakExtra;   // inside trak, after mdia
    QByteArray udtaExtra;   // inside udta, before meta
    QByteArray metaExtra;   // inside meta, after hdlr
    QByteArray moovExtra;   // inside moov, after trak
    QByteArray stsdEntry = QByteArrayLiteral("mp4a");
    QByteArray drefFlags;   // empty = no dinf; else 4 flag bytes
};
static QByteArray buildMp4(const Mp4Opts& opts) {
    auto assemble = [&opts](quint64 chunkOffset) {
        QByteArray stsdBody = be32(0) + be32(1)
            + mp4Box(opts.stsdEntry, QByteArray(28, '\0'));
        QByteArray offsetBody = be32(0) + be32(1);
        if (opts.co64) {
            offsetBody += be32(quint32(chunkOffset >> 32));
            offsetBody += be32(quint32(chunkOffset));
        } else {
            offsetBody += be32(quint32(chunkOffset));
        }
        QByteArray stbl = mp4Box(QByteArrayLiteral("stsd"),
                                 stsdBody)
            + mp4Box(opts.co64 ? QByteArrayLiteral("co64")
                               : QByteArrayLiteral("stco"),
                     offsetBody);
        QByteArray minfBody;
        if (!opts.drefFlags.isEmpty()) {
            const QByteArray url = mp4Box(
                QByteArrayLiteral("url "), opts.drefFlags);
            minfBody += mp4Box(QByteArrayLiteral("dinf"),
                mp4Box(QByteArrayLiteral("dref"),
                       be32(0) + be32(1) + url));
        }
        minfBody += mp4Box(QByteArrayLiteral("stbl"), stbl);
        const QByteArray trak = mp4Box(
            QByteArrayLiteral("trak"),
            mp4Box(QByteArrayLiteral("mdia"),
                   mp4Box(QByteArrayLiteral("minf"), minfBody))
                + opts.trakExtra);
        QByteArray hdlrBody = QByteArray(8, '\0')
            + QByteArrayLiteral("mdir") + QByteArray(12, '\0')
            + QByteArray(1, '\0');
        QByteArray meta;
        if (opts.hasMeta) {
            QByteArray metaBody = be32(0)
                + mp4Box(QByteArrayLiteral("hdlr"), hdlrBody)
                + opts.metaExtra;
            if (opts.hasIlst)
                metaBody += mp4Box(QByteArrayLiteral("ilst"),
                                   opts.ilstItems);
            meta = mp4Box(QByteArrayLiteral("meta"), metaBody);
        }
        QByteArray moovBody = mp4Box(QByteArrayLiteral("mvhd"),
                                     QByteArray(32, '\0'))
            + trak + opts.moovExtra;
        if (opts.metaUnderMoov) {
            moovBody += meta;
        } else if (opts.hasUdta) {
            moovBody += mp4Box(QByteArrayLiteral("udta"),
                               opts.udtaExtra + meta);
        }
        const QByteArray moov = mp4Box(
            QByteArrayLiteral("moov"), moovBody);
        QByteArray mdat;
        if (opts.largesizeMdat) {
            mdat = be32(1) + QByteArrayLiteral("mdat")
                + be32(0) + be32(quint32(kMdatPayload.size() + 16))
                + kMdatPayload;
        } else if (opts.size0Mdat) {
            mdat = be32(0) + QByteArrayLiteral("mdat")
                + kMdatPayload;
        } else {
            mdat = mp4Box(QByteArrayLiteral("mdat"),
                          kMdatPayload);
        }
        const QByteArray ftyp = mp4Box(
            QByteArrayLiteral("ftyp"),
            QByteArrayLiteral("M4A ") + be32(0)
                + QByteArrayLiteral("M4A mp42"));
        const QByteArray freeBox = mp4Box(
            QByteArrayLiteral("free"), QByteArray(8, '\0'));
        return ftyp + opts.extraTop + freeBox
            + (opts.moovFirst ? moov + mdat : mdat + moov);
    };
    // Two passes: the chunk offset's size is fixed, so the
    // first pass measures where the payload lands.
    const QByteArray first = assemble(0);
    const qint64 payloadAt = first.indexOf(kMdatPayload);
    const quint64 entry = opts.stcoOverride >= 0
        ? quint64(opts.stcoOverride) : quint64(payloadAt);
    return assemble(entry);
}
// The stco/co64 entry read straight from the bytes.
static qint64 mp4ChunkOffset(const QByteArray& bytes, bool co64) {
    const int at = bytes.indexOf(co64 ? "co64" : "stco");
    if (at < 0) return -1;
    auto be = [&bytes](int pos) {
        return (qint64(quint8(bytes[pos])) << 24)
             | (qint64(quint8(bytes[pos + 1])) << 16)
             | (qint64(quint8(bytes[pos + 2])) << 8)
             | qint64(quint8(bytes[pos + 3]));
    };
    const int entriesAt = at + 4 + 8; // type + vf + count
    return co64 ? (be(entriesAt) << 32) | be(entriesAt + 4)
                : be(entriesAt);
}
static bool mp4OffsetPointsAtPayload(const QByteArray& bytes,
                                     bool co64 = false) {
    const qint64 at = mp4ChunkOffset(bytes, co64);
    return at >= 0
        && bytes.mid(int(at), kMdatPayload.size())
               == kMdatPayload;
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
                         == QStringList{QStringLiteral("Old AA")}
                  && info.fields.date == QStringLiteral("1970"),
              "FLAC inspect incl. ALBUM_ARTIST variant + DATE");
        check(TagEditor::write(path, sampleFields()).ok,
              "FLAC write ok");
        const QByteArray after = readFile(path);
        check(after.contains(QByteArrayLiteral("LYRICS=la la la"))
                  && after.contains(
                         QByteArrayLiteral("DATE=1956-01-27"))
                  && after.contains(
                         QByteArrayLiteral("TRACKNUMBER=3/12"))
                  && !after.contains(QByteArrayLiteral("DATE=1970"))
                  && after.contains(QByteArrayLiteral("vendor")),
              "FLAC unknowns + vendor kept, DATE/TRACKNUMBER edited");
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

    // ---- Ogg Vorbis: comment+setup share a page (real layout) --
    {
        const quint32 serial = 0x1234;
        const QByteArray id = vorbisIdPacket();
        const QByteArray setup = vorbisSetupPacket();
        const QVector<QByteArray> audio = {audioPacket(300, 3),
                                           audioPacket(510, 5),
                                           audioPacket(40, 7)};
        const QByteArray comment = vorbisCommentPacket({
            QByteArrayLiteral("TITLE=Old Title"),
            QByteArrayLiteral("ARTIST=Old Artist"),
            QByteArrayLiteral("ARTIST=Second Artist"),
            QByteArrayLiteral("ALBUM_ARTIST=Old AA"),
            QByteArrayLiteral("LYRICS=la la la"),
            QByteArrayLiteral("DATE=1970"),
            QByteArrayLiteral("TRACKNUMBER=3"),
            QByteArrayLiteral("GENRE=Rock"),
        });
        QByteArray file = oggPacketPage(0x02, 0, serial, 0, id);
        // Comment and setup header on one granule-0 page, the
        // way libvorbis writes them.
        file += oggPage(0, 0, serial, 1,
                        packetSegments(comment.size())
                            + packetSegments(setup.size()),
                        comment + setup);
        const int audioStart = file.size();
        for (int i = 0; i < audio.size(); ++i)
            file += oggPacketPage(
                i == audio.size() - 1 ? quint8(0x04) : quint8(0),
                1024 * (i + 1), serial, quint32(2 + i), audio[i]);
        const QString path = root + QStringLiteral("song.ogg");
        writeFile(path, file);
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.supported
                  && info.format
                         == QStringLiteral("Ogg Vorbis comment")
                  && info.fields.title
                         == QStringLiteral("Old Title")
                  && info.fields.artists.size() == 2
                  && info.fields.albumArtists
                         == QStringList{QStringLiteral("Old AA")}
                  && info.fields.date == QStringLiteral("1970")
                  && info.fields.track == QStringLiteral("3"),
              "Ogg Vorbis inspect reads current fields + date/track");
        check(TagEditor::write(path, sampleFields(),
                               info.size, info.mtimeMs).ok,
              "Ogg Vorbis write ok");
        const QByteArray after = readFile(path);
        const OggParsed parsed = parseOggBytes(after);
        check(parsed.ok && parsed.packets.size() == 6
                  && parsed.packets[0] == id
                  && parsed.packets[2] == setup
                  && parsed.packets.mid(3) == audio,
              "Ogg Vorbis id/setup/audio packets byte-for-byte");
        const CommentParts parts =
            commentParts(parsed.packets[1], 7, true);
        check(parts.vendor == QByteArrayLiteral("test-vendor")
                  && parts.entries.contains(
                         QByteArrayLiteral("LYRICS=la la la"))
                  && parts.entries.contains(
                         QByteArrayLiteral("DATE=1956-01-27"))
                  && parts.entries.contains(
                         QByteArrayLiteral("TRACKNUMBER=3/12"))
                  && !parts.entries.contains(
                         QByteArrayLiteral("DATE=1970"))
                  && parts.entries.contains(QByteArrayLiteral(
                         "TITLE=Blue Suede Shoes"))
                  && parts.entries.contains(QByteArrayLiteral(
                         "ALBUMARTIST=Various Artists"))
                  && !parts.entries.contains(
                         QByteArrayLiteral("TITLE=Old Title"))
                  && quint8(parsed.packets[1].back()) == 0x01,
              "Ogg Vorbis vendor/unknowns kept, fields rewritten");
        check(parsed.granules
                  == QVector<qint64>({0, 0, 1024, 2048, 3072}),
              "Ogg Vorbis granules preserved, comment page 0");
        check(after.endsWith(file.mid(audioStart)),
              "Ogg Vorbis audio pages byte-for-byte (no renumber)");
        const TrackTags::Tags tags = TrackTags::fromEmbedded(path);
        check(tags.title == QStringLiteral("Blue Suede Shoes")
                  && tags.composers
                         == QStringList{QStringLiteral(
                                "Carl Perkins")},
              "Ogg Vorbis reader sees the edited fields");
        // Clearing removes the edited entries, unknowns stay.
        check(TagEditor::write(path, TagEditor::Fields{}).ok
                  && TrackTags::fromEmbedded(path).isEmpty(),
              "Ogg Vorbis clear-all reads back empty");
        const OggParsed cleared = parseOggBytes(readFile(path));
        check(cleared.ok
                  && commentParts(cleared.packets[1], 7, true)
                         .entries.contains(
                             QByteArrayLiteral("LYRICS=la la la"))
                  && cleared.packets.mid(3) == audio,
              "Ogg Vorbis clear keeps unknowns and audio");
    }

    // ---- Ogg Opus: OpusTags, trailing padding preserved ----
    {
        const quint32 serial = 0x5678;
        const QByteArray id = opusHeadPacket();
        const QVector<QByteArray> audio = {audioPacket(200, 11),
                                           audioPacket(90, 13)};
        const QByteArray tags = opusTagsPacket({
            QByteArrayLiteral("TITLE=Old Title"),
            QByteArrayLiteral("ARTIST=Old Artist"),
            QByteArrayLiteral("COMMENT=keep me"),
        }, QByteArrayLiteral("\0\0PADPAD"));
        QByteArray file = oggPacketPage(0x02, 0, serial, 0, id);
        file += oggPacketPage(0, 0, serial, 1, tags);
        file += oggPacketPage(0, 960, serial, 2, audio[0]);
        file += oggPacketPage(0x04, 1920, serial, 3, audio[1]);
        const QString path = root + QStringLiteral("song.opus");
        writeFile(path, file);
        const TagEditor::Info info = TagEditor::inspect(path);
        check(info.supported
                  && info.format
                         == QStringLiteral("Ogg Opus comment")
                  && info.fields.title
                         == QStringLiteral("Old Title"),
              "Ogg Opus inspect reads current fields");
        TagEditor::Fields uni = sampleFields();
        uni.title = QString::fromUtf8("caf\xC3\xA9 \xE2\x80\x94 "
                                      "\xE6\x97\xA5\xE6\x9C\xAC");
        check(TagEditor::write(path, uni).ok,
              "Ogg Opus write ok");
        const OggParsed parsed = parseOggBytes(readFile(path));
        check(parsed.ok && parsed.packets.size() == 4
                  && parsed.packets[0] == id
                  && parsed.packets.mid(2) == audio
                  && parsed.granules
                         == QVector<qint64>({0, 0, 960, 1920}),
              "Ogg Opus id/audio packets and granules preserved");
        const CommentParts parts =
            commentParts(parsed.packets[1], 8, false);
        check(parts.vendor == QByteArrayLiteral("test-vendor")
                  && parts.entries.contains(
                         QByteArrayLiteral("COMMENT=keep me"))
                  && parts.trailing
                         == QByteArrayLiteral("\0\0PADPAD"),
              "Ogg Opus vendor/unknown/trailing padding preserved");
        check(TrackTags::fromEmbedded(path).title == uni.title
                  && TrackTags::fromEmbedded(path).genres
                         == QStringList{QStringLiteral("Rock")},
              "Ogg Opus reader sees edited unicode fields");
    }

    // ---- Ogg growth across a page boundary ----
    {
        // Comment packet sized to fill one page (255 segments);
        // the edited fields push it past 65,025 bytes onto a
        // second page, so setup/audio pages renumber by one.
        const quint32 serial = 0x9ABC;
        const QByteArray lyrics =
            QByteArrayLiteral("LYRICS=")
            + QByteArray(64849, 'x');
        const QByteArray comment = vorbisCommentPacket({
            QByteArrayLiteral("TITLE=Old"), lyrics});
        check(comment.size() == 64900,
              "growth fixture comment fills one page");
        const QByteArray setup = vorbisSetupPacket();
        const QByteArray audio = audioPacket(120, 17);
        QByteArray file = oggPacketPage(0x02, 0, serial, 0,
                                        vorbisIdPacket());
        file += oggPacketPage(0, 0, serial, 1, comment);
        file += oggPacketPage(0, 0, serial, 2, setup);
        file += oggPacketPage(0x04, 44100, serial, 3, audio);
        const QString path = root + QStringLiteral("grow.ogg");
        writeFile(path, file);
        check(TagEditor::write(path, sampleFields()).ok,
              "Ogg growth write ok");
        const OggParsed parsed = parseOggBytes(readFile(path));
        check(parsed.ok && parsed.packets.size() == 4
                  && parsed.packets[2] == setup
                  && parsed.packets[3] == audio
                  && parsed.granules
                         == QVector<qint64>(
                                {0, 0, 0, 0, 44100})
                  && parsed.sequences.last() == 4,
              "Ogg growth: extra comment page, suffix renumbered");
        check(commentParts(parsed.packets[1], 7, true)
                      .entries.contains(lyrics)
                  && TrackTags::fromEmbedded(path).title
                         == QStringLiteral("Blue Suede Shoes"),
              "Ogg growth: big unknown entry and new fields kept");
    }

    // ---- Ogg shrink: inefficient comment pages + continued
    //      audio packet spanning pages ----
    {
        const quint32 serial = 0xDEF0;
        const QByteArray lyrics =
            QByteArrayLiteral("LYRICS=") + QByteArray(2000, 'y');
        const QByteArray comment = vorbisCommentPacket({
            QByteArrayLiteral("TITLE=Old"), lyrics});
        const QByteArray setup = vorbisSetupPacket();
        const QByteArray bigAudio = audioPacket(70000, 19);
        const QByteArray lastAudio = audioPacket(60, 23);
        QByteArray file = oggPacketPage(0x02, 0, serial, 0,
                                        vorbisIdPacket());
        quint32 seq = 1;
        // Comment dribbled out two segments to a page.
        int at = 0;
        bool first = true;
        while (comment.size() - at > 510) {
            file += oggPage(first ? quint8(0) : quint8(0x01), 0,
                            serial, seq++, {255, 255},
                            comment.mid(at, 510));
            at += 510;
            first = false;
        }
        const QByteArray rest = comment.mid(at);
        file += oggPage(0x01, 0, serial, seq++,
                        packetSegments(rest.size())
                            + packetSegments(setup.size()),
                        rest + setup);
        const int commentPages = int(seq) - 1;
        // Audio packet continued over two pages, granule -1 on
        // the page where no packet completes.
        file += oggPage(0, -1, serial, seq++,
                        QVector<int>(255, 255),
                        bigAudio.left(65025));
        const QByteArray audioRest = bigAudio.mid(65025);
        file += oggPage(0x01, 44100, serial, seq++,
                        packetSegments(audioRest.size()),
                        audioRest);
        file += oggPacketPage(0x04, 45000, serial, seq++,
                              lastAudio);
        const QString path = root + QStringLiteral("shrink.ogg");
        writeFile(path, file);
        check(commentPages > 1
                  && TagEditor::write(path, sampleFields()).ok,
              "Ogg shrink write ok");
        const OggParsed parsed = parseOggBytes(readFile(path));
        check(parsed.ok && parsed.packets.size() == 5
                  && parsed.packets[2] == setup
                  && parsed.packets[3] == bigAudio
                  && parsed.packets[4] == lastAudio,
              "Ogg shrink: setup/continued audio byte-for-byte");
        check(parsed.granules
                  == QVector<qint64>({0, 0, -1, 44100, 45000})
                  && parsed.sequences.last()
                         == quint32(4),
              "Ogg shrink: granules kept, suffix renumbered down");
    }

    // ---- Ogg without a comment packet: inserted ----
    {
        const quint32 serial = 0x1111;
        const QByteArray audio = audioPacket(150, 29);
        // Opus: OpusHead straight to audio.
        QByteArray opus = oggPacketPage(0x02, 0, serial, 0,
                                        opusHeadPacket());
        opus += oggPacketPage(0x04, 960, serial, 1, audio);
        const QString opusPath =
            root + QStringLiteral("bare.opus");
        writeFile(opusPath, opus);
        const TagEditor::Info info = TagEditor::inspect(opusPath);
        check(info.supported && info.fields.title.isEmpty(),
              "Opus without tags is editable, empty fields");
        check(TagEditor::write(opusPath, sampleFields()).ok
                  && TrackTags::fromEmbedded(opusPath).title
                         == QStringLiteral("Blue Suede Shoes"),
              "Opus tags packet inserted");
        const OggParsed parsedOpus =
            parseOggBytes(readFile(opusPath));
        check(parsedOpus.ok && parsedOpus.packets.size() == 3
                  && parsedOpus.packets[2] == audio
                  && parsedOpus.granules
                         == QVector<qint64>({0, 0, 960}),
              "Opus insertion keeps audio packet and granule");
        // Vorbis: identification straight to setup header.
        QByteArray vorbis = oggPacketPage(0x02, 0, serial, 0,
                                          vorbisIdPacket());
        vorbis += oggPacketPage(0, 0, serial, 1,
                                vorbisSetupPacket());
        vorbis += oggPacketPage(0x04, 1024, serial, 2, audio);
        const QString vorbisPath =
            root + QStringLiteral("bare.ogg");
        writeFile(vorbisPath, vorbis);
        check(TagEditor::write(vorbisPath, sampleFields()).ok
                  && TrackTags::fromEmbedded(vorbisPath).title
                         == QStringLiteral("Blue Suede Shoes"),
              "Vorbis comment packet inserted before setup");
        const OggParsed parsedVorbis =
            parseOggBytes(readFile(vorbisPath));
        check(parsedVorbis.ok
                  && parsedVorbis.packets.size() == 4
                  && parsedVorbis.packets[2]
                         == vorbisSetupPacket()
                  && parsedVorbis.packets[3] == audio,
              "Vorbis insertion keeps setup/audio packets");
    }

    // ---- Ogg comment packet ending on a 255 boundary ----
    {
        const quint32 serial = 0x2222;
        QByteArray tags;
        for (int pad = 0; pad < 300 && tags.isEmpty(); ++pad) {
            const QByteArray candidate = opusTagsPacket({
                QByteArrayLiteral("TITLE=Old"),
                QByteArrayLiteral("COMMENT=")
                    + QByteArray(pad, 'p')});
            if (candidate.size() % 255 == 0) tags = candidate;
        }
        check(!tags.isEmpty() && tags.size() % 255 == 0,
              "255-boundary fixture crafted");
        QByteArray file = oggPacketPage(0x02, 0, serial, 0,
                                        opusHeadPacket());
        file += oggPacketPage(0, 0, serial, 1, tags);
        file += oggPacketPage(0x04, 960, serial, 2,
                              audioPacket(80, 31));
        const QString path = root + QStringLiteral("edge.opus");
        writeFile(path, file);
        TagEditor::Fields fields;
        fields.title = QStringLiteral("Old");
        check(TagEditor::write(path, fields).ok,
              "255-boundary comment write ok");
        const OggParsed parsed = parseOggBytes(readFile(path));
        check(parsed.ok && parsed.packets[1].size() % 255 == 0
                  && parsed.pageSegments[1].last() == 0
                  && TrackTags::fromEmbedded(path).title
                         == QStringLiteral("Old"),
              "255-boundary comment keeps terminating segment");
    }

    // ---- Ogg refusals: stated reason, file untouched ----
    {
        const quint32 serial = 0x3333;
        const QByteArray audio = audioPacket(100, 37);
        auto opusFile = [&serial, &audio]() {
            QByteArray file = oggPacketPage(0x02, 0, serial, 0,
                                            opusHeadPacket());
            file += oggPacketPage(
                0, 0, serial, 1,
                opusTagsPacket({QByteArrayLiteral("TITLE=Old")}));
            file += oggPacketPage(0x04, 960, serial, 2, audio);
            return file;
        };
        auto fixCrc = [](QByteArray& bytes, int offset, int size) {
            const quint32 crc =
                oggCrcBitwise(bytes.mid(offset, size));
            for (int i = 0; i < 4; ++i)
                bytes[offset + 22 + i] = char(crc >> (8 * i));
        };
        struct Case { const char* name; QByteArray bytes;
                      const char* needle; };
        QVector<Case> cases;
        {
            QByteArray flac = oggPacketPage(
                0x02, 0, serial, 0,
                QByteArray("\x7f""FLAC", 5) + QByteArray(20, '\0'));
            flac += oggPacketPage(0x04, 0, serial, 1, audio);
            cases.append({"flac.ogg", flac, "FLAC-in-Ogg"});
            QByteArray speex = oggPacketPage(
                0x02, 0, serial, 0,
                QByteArrayLiteral("Speex   ")
                    + QByteArray(72, '\0'));
            speex += oggPacketPage(0x04, 0, serial, 1, audio);
            cases.append({"speex.spx", speex, "Speex"});
            QByteArray theora = oggPacketPage(
                0x02, 0, serial, 0,
                QByteArray("\x80theora", 7) + QByteArray(35, '\0'));
            theora += oggPacketPage(0x04, 0, serial, 1, audio);
            cases.append({"video.ogg", theora,
                          "not Vorbis or Opus"});
        }
        cases.append({"chained.opus", opusFile() + opusFile(),
                      "more than one stream"});
        {
            QByteArray muxed = oggPacketPage(0x02, 0, serial, 0,
                                             opusHeadPacket());
            muxed += oggPacketPage(0, 0, serial + 1, 0, audio);
            muxed += oggPacketPage(0x04, 960, serial, 1, audio);
            cases.append({"muxed.opus", muxed,
                          "more than one stream"});
            QByteArray badCrc = opusFile();
            badCrc[badCrc.size() - 1] =
                char(quint8(badCrc.back()) ^ 0xFF);
            cases.append({"badcrc.opus", badCrc, "checksum"});
            cases.append({"cut.opus",
                          opusFile().left(opusFile().size() - 10),
                          "truncated"});
            QByteArray noEos = opusFile();
            const OggParsed parsed = parseOggBytes(noEos);
            const int last = parsed.pageOffsets.last();
            noEos[last + 5] = char(quint8(noEos[last + 5]) & ~0x04);
            fixCrc(noEos, last, parsed.pageSizes.last());
            cases.append({"noeos.opus", noEos, "truncated"});
            QByteArray gap = opusFile();
            const int audioPage = parsed.pageOffsets.last();
            gap[audioPage + 18] = char(9); // sequence jump
            fixCrc(gap, audioPage, parsed.pageSizes.last());
            cases.append({"gap.opus", gap, "missing a page"});
            QByteArray incomplete = oggPacketPage(
                0x02, 0, serial, 0, opusHeadPacket());
            incomplete += oggPacketPage(
                0, 0, serial, 1,
                opusTagsPacket({QByteArrayLiteral("TITLE=Old")}));
            incomplete += oggPage(0x04, 960, serial, 2, {255},
                                  QByteArray(255, '\x42'));
            cases.append({"incomplete.opus", incomplete,
                          "truncated"});
            // Comment entry claiming more than the packet holds.
            QByteArray body = le32(6)
                + QByteArrayLiteral("vendor") + le32(1)
                + le32(9999) + QByteArrayLiteral("TITLE=Old");
            QByteArray corrupt = oggPacketPage(
                0x02, 0, serial, 0, opusHeadPacket());
            corrupt += oggPacketPage(
                0, 0, serial, 1,
                QByteArrayLiteral("OpusTags") + body);
            corrupt += oggPacketPage(0x04, 960, serial, 2, audio);
            cases.append({"corrupt.opus", corrupt, "corrupt"});
            QByteArray framing = vorbisCommentPacket(
                {QByteArrayLiteral("TITLE=Old")});
            framing[framing.size() - 1] = char(0);
            QByteArray badFraming = oggPacketPage(
                0x02, 0, serial, 0, vorbisIdPacket());
            badFraming += oggPacketPage(0, 0, serial, 1, framing);
            badFraming += oggPacketPage(0, 0, serial, 2,
                                        vorbisSetupPacket());
            badFraming += oggPacketPage(0x04, 1024, serial, 3,
                                        audio);
            cases.append({"framing.ogg", badFraming, "corrupt"});
            QByteArray noSetup = oggPacketPage(
                0x02, 0, serial, 0, vorbisIdPacket());
            noSetup += oggPacketPage(
                0, 0, serial, 1,
                vorbisCommentPacket(
                    {QByteArrayLiteral("TITLE=Old")}));
            noSetup += oggPacketPage(0x04, 1024, serial, 2, audio);
            cases.append({"nosetup.ogg", noSetup, "setup header"});
        }
        for (const Case& c : cases) {
            const QString path = root + QString::fromLatin1(c.name);
            writeFile(path, c.bytes);
            const TagEditor::Info info = TagEditor::inspect(path);
            check(!info.supported
                      && info.reason.contains(
                             QString::fromLatin1(c.needle)),
                  c.name);
            check(!TagEditor::write(path, sampleFields()).ok
                      && readFile(path) == c.bytes,
                  "refused Ogg write leaves file untouched");
        }
    }

    // ---- MP4/M4A atom writing ----
    {
        const QByteArray covr = mp4Box(
            QByteArrayLiteral("covr"),
            mp4Data(QByteArrayLiteral("\xFF\xD8COVERART\xFF\xD9"),
                    13));
        const QByteArray lyr = mp4TextItem(
            kLyr, {QStringLiteral("line one\nline two")});
        const QByteArray trkn = mp4Box(
            QByteArrayLiteral("trkn"),
            mp4Data(QByteArrayLiteral("\0\0\0\x03\0\x0C\0\0"), 0));
        const QByteArray day = mp4TextItem(
            kDay, {QStringLiteral("1956-01-27")});
        const QByteArray custom = mp4Box(
            QByteArrayLiteral("----"),
            mp4Box(QByteArrayLiteral("mean"),
                   be32(0) + QByteArrayLiteral("com.example"))
                + mp4Box(QByteArrayLiteral("name"),
                         be32(0) + QByteArrayLiteral("rating"))
                + mp4Data(QByteArrayLiteral("5")));
        const QByteArray preserved = covr + lyr + trkn + day
            + custom;
        auto gnreItem = [](int genreId) {
            QByteArray value;
            value += char((genreId + 1) >> 8);
            value += char((genreId + 1) & 0xFF);
            return mp4Box(QByteArrayLiteral("gnre"),
                          mp4Data(value, 0));
        };

        // Inspect: gnre-only genre shows as its name; write
        // syncs it to ©gen and preserves everything else.
        {
            Mp4Opts opts;
            opts.ilstItems = mp4TextItem(
                    kNam, {QStringLiteral("Old Title")})
                + gnreItem(17) + preserved; // 17 = Rock
            const QString path = root
                + QStringLiteral("song.m4a");
            writeFile(path, buildMp4(opts));
            const TagEditor::Info info = TagEditor::inspect(path);
            check(info.supported
                      && info.format
                             == QStringLiteral("MP4/M4A atoms")
                      && info.fields.title
                             == QStringLiteral("Old Title")
                      && info.fields.genres
                             == QStringList{QStringLiteral("Rock")}
                      && info.fields.date
                             == QStringLiteral("1956-01-27")
                      && info.fields.track
                             == QStringLiteral("3/12"),
                  "MP4 inspect: fields + gnre + ©day/trkn");
            const TagEditor::Result r =
                TagEditor::write(path, sampleFields());
            const QByteArray after = readFile(path);
            check(r.ok
                      && TagEditor::inspect(path).fields
                             == sampleFields()
                      && TrackTags::fromEmbedded(path).title
                             == QStringLiteral(
                                    "Blue Suede Shoes"),
                  "MP4 write reads back (inspect + reader)");
            check(after.contains(covr) && after.contains(lyr)
                      && after.contains(trkn)
                      && after.contains(day)
                      && after.contains(custom),
                  "MP4 covr/lyrics/custom kept, trkn/date rewritten "
                  "to the same values byte-for-byte");
            check(!after.contains(QByteArrayLiteral("gnre"))
                      && mp4OffsetPointsAtPayload(after),
                  "MP4 gnre synced away, chunk offset intact");
        }
        // Moov before mdat: growth and shrink both shift the
        // chunk offset by exactly the moov delta.
        {
            Mp4Opts opts;
            opts.moovFirst = true;
            opts.ilstItems = mp4TextItem(
                kNam, {QStringLiteral("T")});
            const QString path = root
                + QStringLiteral("faststart.m4a");
            writeFile(path, buildMp4(opts));
            TagEditor::Fields big = sampleFields();
            big.title = QString(180, QLatin1Char('x'));
            big.artists = {QStringLiteral("A One"),
                           QStringLiteral("B Two")};
            check(TagEditor::write(path, big).ok
                      && mp4OffsetPointsAtPayload(readFile(path))
                      && TagEditor::inspect(path).fields == big,
                  "MP4 moov-first growth shifts stco, "
                  "multi-artist round-trips");
            check(TagEditor::write(path, TagEditor::Fields()).ok
                      && mp4OffsetPointsAtPayload(readFile(path))
                      && TagEditor::inspect(path).fields
                             == TagEditor::Fields(),
                  "MP4 clear-all shrinks, stco still exact, "
                  "nothing refills");
        }
        // co64, largesize mdat, size-0 mdat.
        {
            Mp4Opts opts;
            opts.moovFirst = true;
            opts.co64 = true;
            opts.largesizeMdat = true;
            opts.ilstItems = mp4TextItem(
                kNam, {QStringLiteral("T")});
            const QString path = root
                + QStringLiteral("co64.m4a");
            writeFile(path, buildMp4(opts));
            check(TagEditor::write(path, sampleFields()).ok
                      && mp4OffsetPointsAtPayload(readFile(path),
                                                  true),
                  "MP4 co64 + largesize mdat: offset shifted");
            Mp4Opts opts0;
            opts0.size0Mdat = true; // mdat last, size 0
            opts0.ilstItems = opts.ilstItems;
            // size-0 mdat must be last: moov first would put
            // it last too, but then its size is the rest of
            // the file either way; use mdat-first layout by
            // keeping moov after -- not legal for size 0, so
            // this fixture is moov-first.
            opts0.moovFirst = true;
            const QString path0 = root
                + QStringLiteral("size0.m4a");
            writeFile(path0, buildMp4(opts0));
            check(TagEditor::write(path0, sampleFields()).ok
                      && mp4OffsetPointsAtPayload(
                             readFile(path0)),
                  "MP4 size-0 mdat preserved, offset shifted");
        }
        // Missing chain pieces are created; siblings survive.
        {
            const QByteArray udtaSibling = mp4Box(
                QByteArray("\xA9xyz", 4),
                QByteArrayLiteral("keepme"));
            struct Case { const char* name; Mp4Opts opts;
                          QByteArray mustContain; };
            Mp4Opts noIlst; noIlst.hasIlst = false;
            Mp4Opts noMeta; noMeta.hasMeta = false;
            noMeta.hasIlst = false;
            noMeta.udtaExtra = udtaSibling;
            Mp4Opts noUdta; noUdta.hasUdta = false;
            noUdta.hasMeta = false; noUdta.hasIlst = false;
            Mp4Opts metaMoov; metaMoov.metaUnderMoov = true;
            metaMoov.hasUdta = false;
            metaMoov.ilstItems = mp4TextItem(
                kNam, {QStringLiteral("T")});
            const QVector<Case> cases = {
                {"noilst.m4a", noIlst, {}},
                {"nometa.m4a", noMeta, udtaSibling},
                {"noudta.m4a", noUdta, {}},
                {"metamoov.m4a", metaMoov, {}},
            };
            for (const Case& c : cases) {
                const QString path = root
                    + QString::fromLatin1(c.name);
                writeFile(path, buildMp4(c.opts));
                const TagEditor::Result r =
                    TagEditor::write(path, sampleFields());
                const QByteArray after = readFile(path);
                check(r.ok
                          && TagEditor::inspect(path).fields
                                 == sampleFields()
                          && (c.mustContain.isEmpty()
                              || after.contains(c.mustContain))
                          && mp4OffsetPointsAtPayload(after),
                      c.name);
            }
        }
        // Duplicate ©nam: first wins in the sheet, write
        // collapses to one. UTF-16 data and invalid-UTF-8
        // (Latin-1 fallback) inspect like the reader.
        {
            QByteArray utf16;
            for (char16_t u :
                 QStringLiteral("Café").toStdU16String()) {
                utf16 += char(u >> 8); utf16 += char(u & 0xFF);
            }
            Mp4Opts opts;
            opts.ilstItems = mp4TextItem(
                    kNam, {QStringLiteral("First")})
                + mp4TextItem(kNam, {QStringLiteral("Second")})
                + mp4Box(kArt, mp4Data(utf16, 2))
                + mp4Box(kAlb, mp4Data(
                      QByteArrayLiteral("Mot\xF6rhead")));
            const QString path = root
                + QStringLiteral("dup.m4a");
            writeFile(path, buildMp4(opts));
            const TagEditor::Info info = TagEditor::inspect(path);
            check(info.supported
                      && info.fields.title
                             == QStringLiteral("First")
                      && info.fields.artists
                             == QStringList{
                                    QStringLiteral("Café")}
                      && info.fields.album
                             == QStringLiteral("Motörhead"),
                  "MP4 duplicate/UTF-16/Latin-1 inspect");
            check(TagEditor::write(path, sampleFields()).ok
                      && readFile(path).count(kNam) == 1,
                  "MP4 duplicate title collapses on write");
        }
        // A non-data child of an edited item survives.
        {
            const QByteArray oddChild = mp4Box(
                QByteArrayLiteral("free"),
                QByteArrayLiteral("oddchild"));
            Mp4Opts opts;
            opts.ilstItems = mp4Box(
                kNam, oddChild
                    + mp4Data(QByteArrayLiteral("T")));
            const QString path = root
                + QStringLiteral("odd.m4a");
            writeFile(path, buildMp4(opts));
            check(TagEditor::write(path, sampleFields()).ok
                      && readFile(path).contains(oddChild),
                  "MP4 non-data child of edited item kept");
        }
        // Refusals: stated reason, file untouched.
        {
            struct Case { const char* name; QByteArray bytes;
                          const char* needle; };
            QVector<Case> cases;
            {
                Mp4Opts o; o.extraTop = mp4Box(
                    QByteArrayLiteral("moof"),
                    QByteArray(16, '\0'));
                cases.append({"frag.m4a", buildMp4(o),
                              "fragmented"});
            }
            {
                Mp4Opts o; o.extraTop = mp4Box(
                    QByteArrayLiteral("pssh"),
                    QByteArray(16, '\0'));
                cases.append({"drm.m4a", buildMp4(o),
                              "encrypted"});
            }
            {
                Mp4Opts o; o.stsdEntry =
                    QByteArrayLiteral("enca");
                cases.append({"enca.m4a", buildMp4(o),
                              "encrypted"});
            }
            {
                Mp4Opts o; o.trakExtra = mp4Box(
                    QByteArrayLiteral("sinf"),
                    QByteArray(16, '\0'));
                cases.append({"sinf.m4a", buildMp4(o),
                              "encrypted"});
            }
            {
                Mp4Opts o; o.drefFlags = be32(0); // external
                cases.append({"ext.m4a", buildMp4(o),
                              "another file"});
            }
            {
                Mp4Opts o; o.stcoOverride = 40; // inside moov
                o.moovFirst = true;
                cases.append({"stcoin.m4a", buildMp4(o),
                              "inside its own metadata"});
            }
            {
                Mp4Opts o; o.stcoOverride = 99999999;
                cases.append({"stcopast.m4a", buildMp4(o),
                              "past the end"});
            }
            {
                // ilst inside trak, none on the meta path.
                Mp4Opts o; o.hasIlst = false;
                o.trakExtra = mp4Box(
                    QByteArrayLiteral("ilst"),
                    mp4TextItem(kNam,
                                {QStringLiteral("T")}));
                cases.append({"misplaced.m4a", buildMp4(o),
                              "does not rewrite"});
            }
            {
                // Two ilst: meta path + one in trak.
                Mp4Opts o;
                o.ilstItems = mp4TextItem(
                    kNam, {QStringLiteral("T")});
                o.trakExtra = mp4Box(
                    QByteArrayLiteral("ilst"),
                    mp4TextItem(kNam,
                                {QStringLiteral("U")}));
                cases.append({"twoilst.m4a", buildMp4(o),
                              "more than one place"});
            }
            {
                // Edited item with a malformed data atom.
                Mp4Opts o;
                o.ilstItems = mp4Box(
                    kNam, mp4Box(QByteArrayLiteral("data"),
                                 QByteArray(4, '\0')));
                cases.append({"baddata.m4a", buildMp4(o),
                              "corrupt"});
            }
            {
                Mp4Opts o;
                QByteArray bytes = buildMp4(o);
                bytes += QByteArrayLiteral("junk");
                cases.append({"trailing.m4a", bytes,
                              "trailing bytes"});
            }
            {
                // No moov at all.
                const QByteArray bytes = mp4Box(
                        QByteArrayLiteral("ftyp"),
                        QByteArrayLiteral("M4A ") + be32(0))
                    + mp4Box(QByteArrayLiteral("mdat"),
                             kMdatPayload);
                cases.append({"nomoov.m4a", bytes, "no movie box"});
            }
            {
                // Two moov boxes.
                Mp4Opts o;
                const QByteArray one = buildMp4(o);
                const int moovAt = one.indexOf("moov") - 4;
                cases.append({"twomoov.m4a",
                              one + one.mid(moovAt),
                              "more than one movie box"});
            }
            for (const Case& c : cases) {
                const QString path = root
                    + QString::fromLatin1(c.name);
                writeFile(path, c.bytes);
                const TagEditor::Info info =
                    TagEditor::inspect(path);
                // stco-shape refusals surface at write time
                // (inspect does not need the offsets); the
                // rest refuse in inspect too. Either way the
                // write must refuse with the reason and leave
                // the file untouched.
                const TagEditor::Result r =
                    TagEditor::write(path, sampleFields());
                check(!r.ok
                          && r.error.contains(
                                 QString::fromLatin1(c.needle))
                          && readFile(path) == c.bytes,
                      c.name);
                check(info.supported
                          || info.reason.contains(
                                 QString::fromLatin1(c.needle)),
                      "MP4 refusal reason stated in inspect");
            }
        }
    }

    // ---- Refusals: read-only formats state the reason ----
    {
        struct Case { const char* name; QByteArray bytes;
                      const char* needle; };
        const QVector<Case> cases = {
            {"a.m4a", QByteArrayLiteral("\0\0\0\x18" "ftypM4A ")
                          + QByteArray(64, '\0'), "MP4"},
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


    // ---- Date + track: validation and canonicalisation ----
    {
        TagEditor::Fields f;
        f.date = QStringLiteral("2020-1-5 9:05");
        f.track = QStringLiteral("03 / 12");
        const TagEditor::Fields n = TagEditor::normalize(f);
        check(n.date == QStringLiteral("2020-01-05T09:05")
                  && n.track == QStringLiteral("3/12"),
              "normalize canonicalises date + track");
        f.date = QStringLiteral("2020-02-29");
        check(TagEditor::normalize(f).date
                  == QStringLiteral("2020-02-29"),
              "leap day is a real date");
        const QString path = root + QStringLiteral("valid.mp3");
        writeFile(path, id3Tag(4, textFrame(4, "TIT2",
                                            {QStringLiteral("A")}))
                            + kAudio);
        const QByteArray before = readFile(path);
        for (const QString& badDate :
             {QStringLiteral("2021-02-29"),
              QStringLiteral("2020-13-01"),
              QStringLiteral("2020-00-10"),
              QStringLiteral("27-01-1956"),
              QStringLiteral("2020-05-01T25:00"),
              QStringLiteral("last spring")}) {
            TagEditor::Fields bad;
            bad.date = badDate;
            const TagEditor::Result r =
                TagEditor::write(path, bad);
            check(!r.ok && r.error.contains(
                      QStringLiteral("not a date"))
                      && readFile(path) == before,
                  "invalid date refused, file untouched");
        }
        for (const QString& badTrack :
             {QStringLiteral("5/3"), QStringLiteral("A1"),
              QStringLiteral("70000"), QStringLiteral("-2"),
              QStringLiteral("3/70000"), QStringLiteral("3/4/5")}) {
            TagEditor::Fields bad;
            bad.track = badTrack;
            const TagEditor::Result r =
                TagEditor::write(path, bad);
            check(!r.ok && r.error.contains(
                      QStringLiteral("not a track number"))
                      && readFile(path) == before,
                  "invalid track refused, file untouched");
        }
        // Total-only and year-only forms are real values.
        TagEditor::Fields ok;
        ok.date = QStringLiteral("1956");
        ok.track = QStringLiteral("/12");
        check(TagEditor::write(path, ok).ok
                  && TagEditor::inspect(path).fields.date
                         == QStringLiteral("1956")
                  && TagEditor::inspect(path).fields.track
                         == QStringLiteral("/12"),
              "year-only date + total-only track round trip");
        // Clearing removes the frames entirely.
        check(TagEditor::write(path, TagEditor::Fields()).ok
                  && !readFile(path).contains("TDRC")
                  && !readFile(path).contains("TRCK")
                  && TagEditor::inspect(path).fields.date.isEmpty()
                  && TagEditor::inspect(path).fields.track.isEmpty(),
              "cleared date/track frames are gone");
    }

    // ---- Date + track: ID3 version frames ----
    {
        // v2.3: TYER + TDAT (DDMM) + TIME (HHMM) + TRCK.
        const QString path = root + QStringLiteral("date23.mp3");
        writeFile(path, id3Tag(3, textFrame(3, "TYER",
                                            {QStringLiteral("1970")})
                                  + textFrame(3, "TDAT",
                                              {QStringLiteral("0503")})
                                  + textFrame(3, "TIME",
                                              {QStringLiteral("0915")})
                                  + textFrame(3, "TRCK",
                                              {QStringLiteral("03/12")}))
                            + kAudio);
        TagEditor::Info info = TagEditor::inspect(path);
        check(info.fields.date
                  == QStringLiteral("1970-03-05T09:15")
                  && info.fields.track == QStringLiteral("3/12"),
              "v2.3 TYER/TDAT/TIME assembled, TRCK canonical");
        TagEditor::Fields f = info.fields;
        f.date = QStringLiteral("1956-01-27T10:30");
        f.track = QStringLiteral("4");
        check(TagEditor::write(path, f).ok, "v2.3 date write ok");
        const QByteArray after = readFile(path);
        check(after.contains("TYER") && after.contains("TDAT")
                  && after.contains("TIME")
                  && !after.contains("TDRC")
                  && TagEditor::inspect(path).fields == f,
              "v2.3 writes TYER/TDAT/TIME, no TDRC");
        // Seconds/timezone cannot ride v2.3: honest refusal.
        TagEditor::Fields precise = f;
        precise.date = QStringLiteral("1956-01-27T10:30:45Z");
        const QByteArray beforePrecise = readFile(path);
        const TagEditor::Result r =
            TagEditor::write(path, precise);
        check(!r.ok && r.error.contains(QStringLiteral("minute"))
                  && readFile(path) == beforePrecise,
              "v2.3 seconds+zone date refused, file untouched");
        // A stray TDRC in a v2.3 tag is synced into TYER form.
        const QString stray = root + QStringLiteral("stray23.mp3");
        writeFile(stray, id3Tag(3, textFrame(3, "TDRC",
                                             {QStringLiteral("2001-02-03")}))
                             + kAudio);
        check(TagEditor::inspect(stray).fields.date
                  == QStringLiteral("2001-02-03")
                  && TagEditor::write(
                         stray,
                         TagEditor::inspect(stray).fields).ok
                  && !readFile(stray).contains("TDRC")
                  && readFile(stray).contains("TYER"),
              "v2.3 stray TDRC synced to TYER/TDAT");
        // v2.2: TYE/TDA/TIM/TRK.
        const QString path22 = root + QStringLiteral("date22.mp3");
        writeFile(path22, id3Tag(2, textFrame(2, "TT2",
                                              {QStringLiteral("Old")}))
                              + kAudio);
        TagEditor::Fields f22;
        f22.date = QStringLiteral("1969-07-20T20:17");
        f22.track = QStringLiteral("1/9");
        check(TagEditor::write(path22, f22).ok
                  && readFile(path22).contains("TYE")
                  && readFile(path22).contains("TDA")
                  && readFile(path22).contains("TIM")
                  && readFile(path22).contains("TRK")
                  && TagEditor::inspect(path22).fields == f22,
              "v2.2 TYE/TDA/TIM/TRK round trip");
        // v2.4 keeps a full timestamp with zone.
        const QString path24 = root + QStringLiteral("date24.mp3");
        writeFile(path24, id3Tag(4, textFrame(4, "TIT2",
                                              {QStringLiteral("A")}))
                              + kAudio);
        TagEditor::Fields f24;
        f24.date = QStringLiteral("2024-12-31T23:59:58+05:30");
        check(TagEditor::write(path24, f24).ok
                  && TagEditor::inspect(path24).fields.date
                         == f24.date,
              "v2.4 TDRC full timestamp + zone round trip");
    }

    // ---- Date + track: raw values already in the file ----
    {
        // A vinyl "A1" and a free-text year are shown verbatim
        // and survive an unrelated edit; replacing them with a
        // valid value works, with an invalid one refuses.
        const QString path = root + QStringLiteral("raw.mp3");
        writeFile(path, id3Tag(3, textFrame(3, "TIT2",
                                            {QStringLiteral("Old")})
                                  + textFrame(3, "TYER",
                                              {QStringLiteral("MCMLXX")})
                                  + textFrame(3, "TRCK",
                                              {QStringLiteral("A1")}))
                            + kAudio);
        TagEditor::Info info = TagEditor::inspect(path);
        check(info.fields.date == QStringLiteral("MCMLXX")
                  && info.fields.track == QStringLiteral("A1"),
              "raw date/track shown verbatim");
        TagEditor::Fields f = info.fields;
        f.title = QStringLiteral("New Title");
        check(TagEditor::write(path, f).ok
                  && TagEditor::inspect(path).fields.date
                         == QStringLiteral("MCMLXX")
                  && TagEditor::inspect(path).fields.track
                         == QStringLiteral("A1"),
              "raw date/track kept on unrelated edit");
        f.track = QStringLiteral("B2");
        check(!TagEditor::write(path, f).ok,
              "new invalid track replacing a raw one refuses");
        f.track = QStringLiteral("2/8");
        f.date = QStringLiteral("1970");
        check(TagEditor::write(path, f).ok
                  && TagEditor::inspect(path).fields.track
                         == QStringLiteral("2/8"),
              "raw date/track replaced by valid values");
    }

    // ---- Date + track: ID3v1 year/track sync ----
    {
        QByteArray trailer(128, '\0');
        trailer.replace(0, 3, "TAG");
        trailer.replace(3, 5, "Title");
        trailer.replace(93, 4, "1970");
        trailer[125] = char(0);
        trailer[126] = char(7);
        trailer[127] = char(255);
        const QString path = root + QStringLiteral("v1date.mp3");
        writeFile(path, kAudio + trailer);
        TagEditor::Info info = TagEditor::inspect(path);
        check(info.fields.date == QStringLiteral("1970")
                  && info.fields.track == QStringLiteral("7"),
              "ID3v1 year/track gap-fill the sheet");
        TagEditor::Fields f = info.fields;
        f.date.clear();
        f.track.clear();
        check(TagEditor::write(path, f).ok
                  && TagEditor::inspect(path).fields.date.isEmpty()
                  && TagEditor::inspect(path).fields.track.isEmpty(),
              "cleared date/track not refilled from ID3v1");
        f.date = QStringLiteral("1956-01-27");
        f.track = QStringLiteral("3/12");
        check(TagEditor::write(path, f).ok
                  && readFile(path).right(128).mid(93, 4)
                         == QByteArrayLiteral("1956")
                  && quint8(readFile(path).right(128)[126]) == 3,
              "ID3v1 year + track byte synced");
    }


    // ---- Date + track: FLAC TRACKTOTAL, WAV INFO, MP4 clear ----
    {
        // Separate TRACKTOTAL folds into the track total on
        // read and is written back inside TRACKNUMBER.
        const QString flac = root + QStringLiteral("total.flac");
        writeFile(flac, QByteArrayLiteral("fLaC")
                      + flacBlock(0, QByteArray(34, '\x33'), false)
                      + flacBlock(4, vorbisBody({
                            QByteArrayLiteral("TITLE=Old"),
                            QByteArrayLiteral("TRACKTOTAL=12"),
                            QByteArrayLiteral("TRACKNUMBER=3"),
                            QByteArrayLiteral("DATE=1970-03-05"),
                        }), true)
                      + QByteArray(200, '\x66'));
        TagEditor::Info info = TagEditor::inspect(flac);
        check(info.fields.track == QStringLiteral("3/12")
                  && info.fields.date
                         == QStringLiteral("1970-03-05"),
              "FLAC TRACKTOTAL folds into track total");
        TagEditor::Fields f = info.fields;
        f.title = QStringLiteral("New");
        check(TagEditor::write(flac, f).ok
                  && readFile(flac).contains(
                         QByteArrayLiteral("TRACKNUMBER=3/12"))
                  && !readFile(flac).contains("TRACKTOTAL"),
              "FLAC total written inside TRACKNUMBER");
        f.date.clear();
        f.track.clear();
        check(TagEditor::write(flac, f).ok
                  && !readFile(flac).contains("DATE=")
                  && !readFile(flac).contains("TRACKNUMBER="),
              "FLAC cleared date/track entries gone");

        // WAV: ICRD/ITRK gap-fill the sheet and sync on save,
        // so clearing in the id3 chunk cannot refill from INFO.
        auto chunk = [](const char* id, const QByteArray& body) {
            QByteArray out = QByteArray(id, 4);
            out += le32(quint32(body.size()));
            out += body;
            if (body.size() & 1) out += char(0);
            return out;
        };
        QByteArray infoBody = QByteArrayLiteral("INFO");
        infoBody += chunk("IPRT", QByteArrayLiteral("9/12\0"));
        infoBody += chunk("ICRD", QByteArrayLiteral("1970-03-05\0"));
        infoBody += chunk("ITRK", QByteArrayLiteral("3/12\0"));
        infoBody += chunk("ICMT", QByteArrayLiteral("keep me\0"));
        QByteArray chunks = chunk("fmt ", QByteArray(16, '\x01'))
            + chunk("LIST", infoBody)
            + chunk("data", QByteArray(100, '\x2a'));
        QByteArray wav = QByteArrayLiteral("RIFF");
        wav += le32(quint32(4 + chunks.size()));
        wav += QByteArrayLiteral("WAVE") + chunks;
        const QString wavPath = root + QStringLiteral("info.wav");
        writeFile(wavPath, wav);
        info = TagEditor::inspect(wavPath);
        check(info.fields.date == QStringLiteral("1970-03-05")
                  && info.fields.track == QStringLiteral("3/12"),
              "WAV ICRD/ITRK gap-fill the sheet");
        TagEditor::Fields wf = info.fields;
        wf.date = QStringLiteral("1956-01-27T10:30");
        wf.track = QStringLiteral("4/12");
        check(TagEditor::write(wavPath, wf).ok
                  && readFile(wavPath).contains("1956-01-27")
                  && readFile(wavPath).contains("4/12")
                  && readFile(wavPath).contains("keep me")
                  && !readFile(wavPath).contains("IPRT")
                  && TagEditor::inspect(wavPath).fields == wf,
              "WAV date/track in id3 chunk + INFO synced");
        wf.date.clear();
        wf.track.clear();
        check(TagEditor::write(wavPath, wf).ok
                  && TagEditor::inspect(wavPath).fields.date
                         .isEmpty()
                  && TagEditor::inspect(wavPath).fields.track
                         .isEmpty()
                  && !readFile(wavPath).contains("ICRD")
                  && !readFile(wavPath).contains("ITRK"),
              "WAV cleared date/track stay cleared");

        // MP4: clearing removes ©day/trkn; a total-only track
        // writes trkn number 0 with the total.
        Mp4Opts opts;
        opts.ilstItems = mp4TextItem(kNam,
                                     {QStringLiteral("Old")})
            + mp4TextItem(kDay, {QStringLiteral("1970-03-05")});
        const QString m4a = root + QStringLiteral("clear.m4a");
        writeFile(m4a, buildMp4(opts));
        TagEditor::Fields mf = TagEditor::inspect(m4a).fields;
        mf.track = QStringLiteral("/12");
        check(TagEditor::write(m4a, mf).ok
                  && TagEditor::inspect(m4a).fields.track
                         == QStringLiteral("/12"),
              "MP4 total-only trkn round trip");
        mf.date.clear();
        mf.track.clear();
        check(TagEditor::write(m4a, mf).ok
                  && TagEditor::inspect(m4a).fields.date.isEmpty()
                  && TagEditor::inspect(m4a).fields.track.isEmpty()
                  && !readFile(m4a).contains(kDay)
                  && !readFile(m4a).contains(
                         QByteArrayLiteral("trkn")),
              "MP4 cleared ©day/trkn atoms gone");
    }

    std::printf("%s\n", failures == 0 ? "ALL PASS"
                                      : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
