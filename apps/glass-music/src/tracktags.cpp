#include "tracktags.h"

#include <QFile>
#include <QStringDecoder>

namespace {
// Caps: a title/artist/album/genre/composer value is a name, not a
// document. Anything past these is a corrupt tag; reads stay bounded
// whatever a header claims, and the scan never loads audio or cover
// art — title/artist/album ride the same single seek-walk the genre/
// composer scan already paid for, so rows cost no second file pass.
constexpr qint64 kMaxValueBytes = 64 * 1024;   // one frame/box body
constexpr qint64 kMaxTagBytes = 16 * 1024 * 1024; // unsync ID3 / FLAC
constexpr int kMaxValues = 16;                 // per field, per track
constexpr int kMaxValueChars = 200;

const char* const kGenreNames[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk",
    "Grunge", "Hip-Hop", "Jazz", "Metal", "New Age", "Oldies", "Other",
    "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno", "Industrial",
    "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack",
    "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk",
    "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House",
    "Game", "Sound Clip", "Gospel", "Noise", "AlternRock", "Bass",
    "Soul", "Punk", "Space", "Meditative", "Instrumental Pop",
    "Instrumental Rock", "Ethnic", "Gothic", "Darkwave",
    "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance",
    "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta", "Top 40",
    "Christian Rap", "Pop/Funk", "Jungle", "Native American", "Cabaret",
    "New Wave", "Psychadelic", "Rave", "Showtunes", "Trailer", "Lo-Fi",
    "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical",
    "Rock & Roll", "Hard Rock", "Folk", "Folk-Rock", "National Folk",
    "Swing", "Fast Fusion", "Bebob", "Latin", "Revival", "Celtic",
    "Bluegrass", "Avantgarde", "Gothic Rock", "Progressive Rock",
    "Psychedelic Rock", "Symphonic Rock", "Slow Rock", "Big Band",
    "Chorus", "Easy Listening", "Acoustic", "Humour", "Speech",
    "Chanson", "Opera", "Chamber Music", "Sonata", "Symphony",
    "Booty Bass", "Primus", "Porn Groove", "Satire", "Slow Jam",
    "Club", "Tango", "Samba", "Folklore", "Ballad", "Power Ballad",
    "Rhythmic Soul", "Freestyle", "Duet", "Punk Rock", "Drum Solo",
    "A Cappella", "Euro-House", "Dance Hall", "Goa", "Drum & Bass",
    "Club-House", "Hardcore", "Terror", "Indie", "BritPop",
    "Negerpunk", "Polsk Punk", "Beat", "Christian Gangsta Rap",
    "Heavy Metal", "Black Metal", "Crossover",
    "Contemporary Christian", "Christian Rock", "Merengue", "Salsa",
    "Thrash Metal", "Anime", "JPop", "Synthpop",
};

QString cleanValue(const QString& raw) {
    // Trim, collapse internal whitespace runs, cap the length: a
    // value with newlines or 10k characters is a corrupt tag.
    QString out;
    out.reserve(qMin(raw.size(), kMaxValueChars));
    bool pendingSpace = false;
    for (QChar c : raw) {
        if (c == QChar('\0')) break;
        if (c.isSpace()) { pendingSpace = !out.isEmpty(); continue; }
        if (pendingSpace) { out += QLatin1Char(' '); pendingSpace = false; }
        out += c;
        if (out.size() >= kMaxValueChars) break;
    }
    return out;
}

void addValue(QStringList& list, const QString& raw) {
    const QString value = cleanValue(raw);
    if (value.isEmpty() || list.size() >= kMaxValues) return;
    for (const QString& existing : list)
        if (existing.compare(value, Qt::CaseInsensitive) == 0) return;
    list.append(value);
}

void addGenre(TrackTags::Tags& tags, const QString& raw) {
    for (const QString& genre : TrackTags::parseGenreValue(raw))
        addValue(tags.genres, genre);
}

enum class Field { Title, Artist, AlbumArtist, Album, Genre, Composer };

// One raw value into its field. Title/album keep the first non-empty
// value (a second TIT2/©nam is a tagger duplicate, not a longer
// title); artist/album-artist/genre/composer accumulate deduped.
// Whitespace-only values clean to empty and count as absent, so the
// filename/folder fallback still applies to that field.
void addField(TrackTags::Tags& tags, Field field, const QString& raw) {
    switch (field) {
    case Field::Title:
        if (tags.title.isEmpty()) tags.title = cleanValue(raw);
        break;
    case Field::Artist: addValue(tags.artists, raw); break;
    case Field::AlbumArtist: addValue(tags.albumArtists, raw); break;
    case Field::Album:
        if (tags.album.isEmpty()) tags.album = cleanValue(raw);
        break;
    case Field::Genre: addGenre(tags, raw); break;
    case Field::Composer: addValue(tags.composers, raw); break;
    }
}

quint32 be32(const QByteArray& b, int at) {
    return (quint32(quint8(b[at])) << 24) | (quint32(quint8(b[at + 1])) << 16)
         | (quint32(quint8(b[at + 2])) << 8) | quint32(quint8(b[at + 3]));
}
quint32 le32(const QByteArray& b, int at) {
    return quint32(quint8(b[at])) | (quint32(quint8(b[at + 1])) << 8)
         | (quint32(quint8(b[at + 2])) << 16)
         | (quint32(quint8(b[at + 3])) << 24);
}

QString decodeUtf16(const QByteArray& bytes, bool bigEndian) {
    QVector<char16_t> units;
    units.reserve(bytes.size() / 2);
    for (int i = 0; i + 1 < bytes.size(); i += 2) {
        const auto a = quint8(bytes[i]), b = quint8(bytes[i + 1]);
        units.append(char16_t(bigEndian ? (a << 8) | b : (b << 8) | a));
    }
    return QString::fromUtf16(units.constData(), units.size());
}

// ID3 text encodings: 0 Latin-1, 1 UTF-16 (BOM), 2 UTF-16BE, 3 UTF-8.
QString decodeId3Text(const QByteArray& bytes, int encoding) {
    switch (encoding) {
    case 0:
        return QString::fromLatin1(bytes);
    case 1:
        if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFF
                && quint8(bytes[1]) == 0xFE)
            return decodeUtf16(bytes.mid(2), false);
        if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFE
                && quint8(bytes[1]) == 0xFF)
            return decodeUtf16(bytes.mid(2), true);
        return decodeUtf16(bytes, true); // BOM-less: spec default
    case 2:
        return decodeUtf16(bytes, true);
    default:
        return QString::fromUtf8(bytes);
    }
}

// Plain text bytes (MP4 data): UTF-16 by BOM, else UTF-8 with a
// Latin-1 fallback when the bytes are not valid UTF-8.
QString decodeTextBytes(const QByteArray& bytes) {
    if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFF
            && quint8(bytes[1]) == 0xFE)
        return decodeUtf16(bytes.mid(2), false);
    if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFE
            && quint8(bytes[1]) == 0xFF)
        return decodeUtf16(bytes.mid(2), true);
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString text = decoder.decode(bytes);
    if (decoder.hasError()) return QString::fromLatin1(bytes);
    return text;
}

// One text-frame body: encoding byte + value(s). Multiple values are
// NUL-separated (v2.4; harmless to split for earlier versions too).
void addTextFrame(TrackTags::Tags& tags, Field field,
                  const QByteArray& body) {
    if (body.isEmpty() || body.size() > kMaxValueBytes) return;
    const QString text = decodeId3Text(body.mid(1), quint8(body[0]));
    for (const QString& value : text.split(QChar('\0')))
        addField(tags, field, value);
}

// ---- ID3v2 -------------------------------------------------------------
// Seek-walk the frames: only the wanted text bodies (TIT2/TPE1/TPE2/
// TALB/TCON/TCOM, v2.2 TT2/TP1/TP2/TAL/TCO/TCM) are read, everything
// else (cover art included) is skipped by seeking. A tag with the
// unsynchronisation flag cannot be seek-walked (stuffed zero bytes
// shift every offset), so that rare case reads + de-stuffs the tag
// in memory, capped like the lyrics parser.
// base: ID3 tag offset (0, or inside a WAV "id3 " chunk).
TrackTags::Tags fromId3(QFile& file, qint64 base = 0) {
    TrackTags::Tags tags;
    file.seek(base);
    const QByteArray head = file.read(10);
    if (head.size() < 10 || !head.startsWith("ID3")) return tags;
    const int major = quint8(head[3]);
    if (major < 2 || major > 4) return tags;
    const quint8 flags = quint8(head[5]);
    qint64 tagSize = 0; // syncsafe
    for (int i = 6; i < 10; ++i) {
        if (quint8(head[i]) & 0x80) return tags; // not syncsafe: corrupt
        tagSize = (tagSize << 7) | (quint8(head[i]) & 0x7F);
    }
    const qint64 tagEnd = qMin<qint64>(base + 10 + tagSize, file.size());

    QByteArray memory; // de-stuffed tag body, unsync case only
    qint64 at = base + 10;
    if (flags & 0x80) {
        if (tagSize > kMaxTagBytes) return tags;
        const QByteArray raw = file.read(tagSize);
        memory.reserve(raw.size());
        for (int i = 0; i < raw.size(); ++i) {
            memory += raw[i];
            if (quint8(raw[i]) == 0xFF && i + 1 < raw.size()
                    && raw[i + 1] == '\0')
                ++i;
        }
        at = 0;
    }
    const qint64 limit = memory.isEmpty() ? tagEnd : memory.size();
    if (!memory.isEmpty()) at = 0; // offsets are into the de-stuffed tag
    auto readAt = [&](qint64 pos, qint64 count) -> QByteArray {
        if (!memory.isEmpty()) return memory.mid(int(pos), int(count));
        if (!file.seek(pos)) return {};
        return file.read(count);
    };

    if ((flags & 0x40) && major >= 3) { // extended header
        const QByteArray extHead = readAt(at, 4);
        if (extHead.size() < 4) return tags;
        const qint64 ext = major == 4
            ? ((qint64(quint8(extHead[0]) & 0x7F) << 21)
               | (qint64(quint8(extHead[1]) & 0x7F) << 14)
               | (qint64(quint8(extHead[2]) & 0x7F) << 7)
               | (quint8(extHead[3]) & 0x7F))
            : qint64(be32(extHead, 0)) + 4;
        if (ext < 4 || at + ext > limit) return tags;
        at += ext;
    }

    const int headerSize = major == 2 ? 6 : 10;
    for (int frames = 0; frames < 512 && at + headerSize <= limit; ++frames) {
        const QByteArray fh = readAt(at, headerSize);
        if (fh.size() < headerSize) break;
        QString id;
        qint64 frameSize = 0;
        quint8 flagByte2 = 0;
        if (major == 2) {
            id = QString::fromLatin1(fh.left(3));
            frameSize = (qint64(quint8(fh[3])) << 16)
                      | (qint64(quint8(fh[4])) << 8) | quint8(fh[5]);
        } else {
            id = QString::fromLatin1(fh.left(4));
            flagByte2 = quint8(fh[9]);
            if (major == 4) {
                bool bad = false;
                for (int i = 0; i < 4; ++i) {
                    if (quint8(fh[4 + i]) & 0x80) { bad = true; break; }
                    frameSize = (frameSize << 7) | (quint8(fh[4 + i]) & 0x7F);
                }
                if (bad) break;
            } else {
                frameSize = be32(fh, 4);
            }
        }
        if (id.trimmed().isEmpty()) break; // padding
        const qint64 bodyAt = at + headerSize;
        if (bodyAt + frameSize > limit) break; // truncated frame
        // v2.2 ids are the 3-letter forms; matching both spellings
        // in any version is harmless (a v2.3 tag never carries TT2).
        Field field = Field::Genre;
        bool wanted = true;
        if (id == QStringLiteral("TIT2") || id == QStringLiteral("TT2"))
            field = Field::Title;
        else if (id == QStringLiteral("TPE1")
                 || id == QStringLiteral("TP1"))
            field = Field::Artist;
        else if (id == QStringLiteral("TPE2")
                 || id == QStringLiteral("TP2"))
            field = Field::AlbumArtist;
        else if (id == QStringLiteral("TALB")
                 || id == QStringLiteral("TAL"))
            field = Field::Album;
        else if (id == QStringLiteral("TCON")
                 || id == QStringLiteral("TCO"))
            field = Field::Genre;
        else if (id == QStringLiteral("TCOM")
                 || id == QStringLiteral("TCM"))
            field = Field::Composer;
        else
            wanted = false;
        if (wanted && frameSize > 0 && frameSize <= kMaxValueBytes) {
            // Compressed/encrypted frames cannot be read honestly;
            // grouping / data-length prefixes are skipped over.
            qint64 skip = 0;
            bool unreadable = false;
            if (major == 3) {
                if (flagByte2 & 0xC0) unreadable = true; // compr./encr.
                if (flagByte2 & 0x20) skip += 1;         // grouping
            } else if (major == 4) {
                if (flagByte2 & 0x0C) unreadable = true; // compr./encr.
                if (flagByte2 & 0x40) skip += 1;         // grouping
                if (flagByte2 & 0x01) skip += 4;         // data length
            }
            if (!unreadable && skip < frameSize) {
                QByteArray body = readAt(bodyAt + skip, frameSize - skip);
                if (major == 4 && (flagByte2 & 0x02)
                        && memory.isEmpty()) {
                    // Per-frame unsynchronisation.
                    QByteArray clean;
                    clean.reserve(body.size());
                    for (int i = 0; i < body.size(); ++i) {
                        clean += body[i];
                        if (quint8(body[i]) == 0xFF
                                && i + 1 < body.size() && body[i + 1] == '\0')
                            ++i;
                    }
                    body = clean;
                }
                addTextFrame(tags, field, body);
            }
        }
        at = bodyAt + frameSize;
    }
    return tags;
}

// ID3v1 trailer: 128 bytes, "TAG" + title/artist/album (30 bytes
// each, space/NUL padded, Latin-1) + year/comment/track + genre byte
// (255 = none). Fills whichever of those fields ID3v2 left empty —
// a v2 title still wins over the trailer's — and is the only source
// on old MP3s with no v2 tag. No composer/album-artist exists here.
void addId3v1(QFile& file, TrackTags::Tags& tags) {
    if (file.size() < 128) return;
    if (!tags.title.isEmpty() && !tags.artists.isEmpty()
            && !tags.album.isEmpty() && !tags.genres.isEmpty())
        return; // nothing the trailer could fill; skip the read
    if (!file.seek(file.size() - 128)) return;
    const QByteArray trailer = file.read(128);
    if (trailer.size() < 128 || !trailer.startsWith("TAG")) return;
    auto field = [&trailer](int at) {
        return QString::fromLatin1(trailer.mid(at, 30));
    };
    addField(tags, Field::Title, field(3));
    if (tags.artists.isEmpty())
        addField(tags, Field::Artist, field(33));
    addField(tags, Field::Album, field(63));
    if (tags.genres.isEmpty()) {
        const int id = quint8(trailer[127]);
        if (id != 255)
            addValue(tags.genres, TrackTags::genreNameForId(id));
    }
}

// ---- Vorbis comments (FLAC block / Ogg packet) ------------------------
// Body: vendor string + counted KEY=value entries (UTF-8). Shared by
// the FLAC metadata block and the Ogg Vorbis/Opus comment packet.
TrackTags::Tags fromVorbisComment(const QByteArray& body) {
    TrackTags::Tags tags;
    if (body.size() < 8) return tags;
    int pos = 0;
    const quint32 vendorLen = le32(body, pos); pos += 4;
    if (pos + qint64(vendorLen) + 4 > body.size()) return tags;
    pos += int(vendorLen);
    const quint32 count = le32(body, pos); pos += 4;
    for (quint32 i = 0; i < count && pos + 4 <= body.size(); ++i) {
        const quint32 entryLen = le32(body, pos); pos += 4;
        if (pos + qint64(entryLen) > body.size()) break;
        if (entryLen <= kMaxValueBytes) {
            const QString entry = QString::fromUtf8(
                body.mid(pos, int(entryLen)));
            const int eq = entry.indexOf(QLatin1Char('='));
            if (eq > 0) {
                const QString key = entry.left(eq).toUpper();
                const QString value = entry.mid(eq + 1);
                if (key == QStringLiteral("TITLE"))
                    addField(tags, Field::Title, value);
                else if (key == QStringLiteral("ARTIST"))
                    addField(tags, Field::Artist, value);
                else if (key == QStringLiteral("ALBUMARTIST")
                         || key == QStringLiteral("ALBUM ARTIST")
                         || key == QStringLiteral("ALBUM_ARTIST"))
                    addField(tags, Field::AlbumArtist, value);
                else if (key == QStringLiteral("ALBUM"))
                    addField(tags, Field::Album, value);
                else if (key == QStringLiteral("GENRE"))
                    addField(tags, Field::Genre, value);
                else if (key == QStringLiteral("COMPOSER"))
                    addField(tags, Field::Composer, value);
            }
        }
        pos += int(entryLen);
    }
    return tags;
}

TrackTags::Tags fromFlac(QFile& file) {
    file.seek(4); // past "fLaC"
    for (int block = 0; block < 64; ++block) {
        const QByteArray head = file.read(4);
        if (head.size() < 4) return {};
        const bool last = quint8(head[0]) & 0x80;
        const int type = quint8(head[0]) & 0x7F;
        const qint64 length = (qint64(quint8(head[1])) << 16)
                            | (qint64(quint8(head[2])) << 8)
                            | quint8(head[3]);
        if (type == 4) { // Vorbis comment
            if (length > kMaxTagBytes) return {};
            return fromVorbisComment(file.read(length));
        }
        if (!file.seek(file.pos() + length) || last) return {};
    }
    return {};
}

// ---- Ogg comments (Vorbis / Opus / Speex / FLAC-in-Ogg) ------------
// Pages are walked and packets reassembled (a comment packet with
// cover art or long lyrics spans pages; 255-byte segments continue
// it). Only the first logical stream is read: pages of another
// serial (multiplexed/chained files) are skipped by seeking, and
// the search ends once the header packets are exhausted -- audio is
// never read. Page CRCs are not checked; every length is
// bounds-checked against the file instead.
//
// FLAC-in-Ogg (Xiph mapping): packet 1 is 0x7F "FLAC", version,
// a big-endian header-packet count, then the native FLAC stream
// ("fLaC" + metadata blocks); each following header packet carries
// the next metadata block(s). Concatenating the header packets
// (minus the 9-byte identification prefix) therefore rebuilds the
// native metadata stream, whose Vorbis-comment block (type 4) is
// the tag body. A header count of 0 (some muxers) scans at most 64
// packets and stops at the last metadata block, so audio frames
// are never mistaken for tags. Speex: packet 1 is the "Speex   "
// header, packet 2 is the Vorbis comment body verbatim.

// Walk a rebuilt native-FLAC metadata stream. Sets *done when the
// stream is conclusively finished (comment found, last block seen,
// or corrupt) and returns the comment body when found.
QByteArray flacCommentFromStream(const QByteArray& stream, bool* done) {
    *done = false;
    if (!stream.startsWith("fLaC")) { *done = true; return {}; }
    qint64 pos = 4;
    for (int block = 0; block < 64; ++block) {
        if (pos + 4 > stream.size()) return {}; // need more packets
        const quint8 head = quint8(stream[int(pos)]);
        const bool last = head & 0x80;
        const int type = head & 0x7F;
        const qint64 length = (qint64(quint8(stream[int(pos) + 1])) << 16)
                            | (qint64(quint8(stream[int(pos) + 2])) << 8)
                            | quint8(stream[int(pos) + 3]);
        if (type == 127 || length > kMaxTagBytes) { *done = true; return {}; }
        if (pos + 4 + length > stream.size()) return {}; // incomplete
        if (type == 4) { // Vorbis comment
            *done = true;
            return stream.mid(int(pos + 4), int(length));
        }
        pos += 4 + length;
        if (last) { *done = true; return {}; }
    }
    *done = true;
    return {};
}

QByteArray oggCommentBody(QFile& file) {
    qint64 at = 0;
    qint64 serial = -1;
    QByteArray packet;
    int packets = 0;
    enum class Kind { Unknown, Vorbis, Opus, Speex, Flac };
    Kind kind = Kind::Unknown;
    QByteArray flacStream;      // rebuilt native metadata stream
    int flacHeaderPackets = 0;  // packets still allowed (incl. id)
    for (int page = 0; page < 512; ++page) {
        if (!file.seek(at)) return {};
        const QByteArray head = file.read(27);
        if (head.size() < 27 || !head.startsWith("OggS")
                || quint8(head[4]) != 0)
            return {};
        const int segments = quint8(head[26]);
        const QByteArray table = file.read(segments);
        if (table.size() < segments) return {};
        qint64 payload = 0;
        for (char c : table) payload += quint8(c);
        const qint64 pageEnd = at + 27 + segments + payload;
        if (pageEnd > file.size()) return {};
        const qint64 pageSerial = qint64(le32(head, 14));
        if (serial < 0) serial = pageSerial;
        if (pageSerial != serial) { at = pageEnd; continue; }
        qint64 pos = at + 27 + segments;
        for (int i = 0; i < segments; ++i) {
            const int len = quint8(table[i]);
            if (packet.size() + len > kMaxTagBytes) return {};
            if (!file.seek(pos)) return {};
            packet += file.read(len);
            pos += len;
            if (len >= 255) continue; // packet continues
            ++packets; // packet complete
            if (packets == 1) {
                if (packet.startsWith(QByteArray("\x01vorbis", 7)))
                    kind = Kind::Vorbis;
                else if (packet.startsWith("OpusHead"))
                    kind = Kind::Opus;
                else if (packet.startsWith("Speex   "))
                    kind = Kind::Speex;
                else if (packet.startsWith(QByteArray("\x7f""FLAC", 5))
                         && packet.size() >= 13) {
                    kind = Kind::Flac;
                    const int declared = (quint8(packet[7]) << 8)
                                       | quint8(packet[8]);
                    flacHeaderPackets = declared > 0
                        ? qMin(declared, 64) : 64;
                    flacStream = packet.mid(9);
                    bool done = false;
                    const QByteArray body =
                        flacCommentFromStream(flacStream, &done);
                    if (done) return body;
                } else {
                    return {}; // unknown codec: no comment layout known
                }
            } else if (kind == Kind::Vorbis
                       && packet.startsWith(QByteArray("\x03vorbis", 7))) {
                return packet.mid(7);
            } else if (kind == Kind::Opus && packet.startsWith("OpusTags")) {
                return packet.mid(8);
            } else if (kind == Kind::Speex) {
                return packet; // comment body verbatim
            } else if (kind == Kind::Flac) {
                if (packets > flacHeaderPackets) return {};
                if (flacStream.size() + packet.size() > kMaxTagBytes)
                    return {};
                flacStream += packet;
                bool done = false;
                const QByteArray body =
                    flacCommentFromStream(flacStream, &done);
                if (done) return body;
                if (packets >= flacHeaderPackets) return {};
            } else {
                return {}; // setup/audio first: no comment here
            }
            packet.clear();
        }
        at = pageEnd;
    }
    return {};
}

TrackTags::Tags fromOgg(QFile& file) {
    return fromVorbisComment(oggCommentBody(file));
}

// ---- WAV (RIFF/RIFX/RF64) ---------------------------------------------
// Tags from an embedded ID3v2 "id3 " chunk (what taggers write),
// with LIST INFO filling whichever field the ID3 chunk lacks:
// INAM title, IART artist, IPRD album (the standard product field;
// non-standard IALB accepted only when IPRD is absent), IGNR genre,
// ICOM/IMUS composer (non-standard extensions). Chunks are
// seek-walked (data is skipped, incl. RF64 ds64 sizes), so tags
// after the audio are found without reading it.
TrackTags::Tags fromWav(QFile& file) {
    TrackTags::Tags tags;
    file.seek(0);
    const QByteArray head = file.read(12);
    if (head.size() < 12 || head.mid(8, 4) != "WAVE") return tags;
    const bool bigEndian = head.startsWith("RIFX");
    const bool rf64 = head.startsWith("RF64");
    if (!bigEndian && !rf64 && !head.startsWith("RIFF")) return tags;
    auto u32 = [&](const QByteArray& b, int at) {
        return bigEndian ? be32(b, at) : le32(b, at);
    };
    qint64 dataSize64 = -1;
    qint64 id3At = -1;
    TrackTags::Tags info; // LIST INFO values, gap-fill only
    bool infoAlbumFromIprd = false;
    qint64 at = 12;
    for (int chunk = 0; chunk < 1024 && at + 8 <= file.size(); ++chunk) {
        if (!file.seek(at)) break;
        const QByteArray chead = file.read(8);
        if (chead.size() < 8) break;
        const QByteArray type = chead.left(4);
        qint64 size = u32(chead, 4);
        const qint64 bodyAt = at + 8;
        if (rf64 && size == 0xFFFFFFFF && type == "data")
            size = dataSize64;
        if (size < 0 || bodyAt + size > file.size()) break;
        if (type == "ds64" && size >= 28) {
            const QByteArray body = file.read(28);
            if (body.size() == 28) // riffSize, dataSize, sampleCount…
                dataSize64 = qint64(le32(body, 12)) << 32
                           | le32(body, 8);
        } else if ((type == "id3 " || type == "ID3 ") && id3At < 0) {
            id3At = bodyAt;
        } else if (type == "LIST" && size >= 4
                   && size <= kMaxTagBytes) {
            if (!file.seek(bodyAt)) break;
            const QByteArray list = file.read(size);
            if (list.size() == size && list.left(4) == "INFO") {
                qint64 sub = 4;
                while (sub + 8 <= list.size()) {
                    const qint64 subSize = u32(list, int(sub) + 4);
                    if (subSize < 0 || sub + 8 + subSize > list.size())
                        break;
                    const QByteArray code = list.mid(int(sub), 4);
                    const bool wanted = code == "INAM"
                        || code == "IART" || code == "IPRD"
                        || code == "IALB" || code == "IGNR"
                        || code == "ICOM" || code == "IMUS";
                    if (subSize <= kMaxValueBytes && wanted) {
                        QString value = decodeTextBytes(
                            list.mid(int(sub) + 8, int(subSize)));
                        const int nul = value.indexOf(QChar('\0'));
                        if (nul >= 0) value.truncate(nul);
                        if (code == "INAM")
                            addField(info, Field::Title, value);
                        else if (code == "IART")
                            addField(info, Field::Artist, value);
                        else if (code == "IPRD") {
                            // Standard album field beats an IALB
                            // seen earlier in the list.
                            if (!infoAlbumFromIprd) {
                                info.album.clear();
                                addField(info, Field::Album, value);
                                infoAlbumFromIprd =
                                    !info.album.isEmpty();
                            }
                        } else if (code == "IALB") {
                            if (!infoAlbumFromIprd)
                                addField(info, Field::Album, value);
                        } else if (code == "IGNR")
                            addField(info, Field::Genre, value);
                        else if (info.composers.isEmpty())
                            addField(info, Field::Composer, value);
                    }
                    sub += 8 + subSize + (subSize & 1);
                }
            }
        }
        at = bodyAt + size + (size & 1);
    }
    if (id3At >= 0) tags = fromId3(file, id3At);
    // INFO fills gaps only; an ID3 field always wins its own field.
    if (tags.title.isEmpty()) tags.title = info.title;
    if (tags.artists.isEmpty()) tags.artists = info.artists;
    if (tags.album.isEmpty()) tags.album = info.album;
    if (tags.genres.isEmpty()) tags.genres = info.genres;
    if (tags.composers.isEmpty()) tags.composers = info.composers;
    return tags;
}

// ---- MP4/M4A ©nam/©ART/aART/©alb/©gen/gnre/©wrt ----------------------
// Seek-walk boxes to moov/udta/meta/ilst; mdat is skipped by seeking.
// © is 0xA9 in the box type. A custom ©gen beats the gnre index;
// ©ART beats aART at display time (resolveDisplay), any box order.
struct Mp4Tags {
    TrackTags::Tags tags;
    QStringList indexedGenres;
};

void walkMp4(QFile& file, qint64 start, qint64 end, int depth,
             Mp4Tags& out) {
    qint64 at = start;
    for (int boxes = 0; boxes < 256 && at + 8 <= end; ++boxes) {
        if (!file.seek(at)) return;
        const QByteArray head = file.read(8);
        if (head.size() < 8) return;
        qint64 size = be32(head, 0);
        const QByteArray type = head.mid(4, 4);
        qint64 headerSize = 8;
        if (size == 1) { // 64-bit largesize
            const QByteArray ext = file.read(8);
            if (ext.size() < 8) return;
            size = (qint64(be32(ext, 0)) << 32) | be32(ext, 4);
            headerSize = 16;
        } else if (size == 0) {
            size = end - at; // extends to end of parent/file
        }
        if (size < headerSize || at + size > end) return;
        const qint64 bodyAt = at + headerSize;
        const qint64 bodyEnd = at + size;
        if (depth < 8 && (type == "moov" || type == "udta"
                          || type == "ilst")) {
            walkMp4(file, bodyAt, bodyEnd, depth + 1, out);
        } else if (depth < 8 && type == "meta") {
            walkMp4(file, bodyAt + 4, bodyEnd, depth + 1, out);
        } else if (type == QByteArray("\xA9nam", 4)
                   || type == QByteArray("\xA9" "ART", 4)
                   || type == "aART"
                   || type == QByteArray("\xA9" "alb", 4)
                   || type == QByteArray("\xA9gen", 4)
                   || type == QByteArray("\xA9wrt", 4)
                   || type == "gnre") {
            // Children: "data" boxes (type flags + locale + value);
            // an item may carry several, each is one value.
            qint64 child = bodyAt;
            while (child + 8 <= bodyEnd) {
                if (!file.seek(child)) return;
                const QByteArray chead = file.read(8);
                if (chead.size() < 8) return;
                const qint64 csize = be32(chead, 0);
                if (csize < 8 || child + csize > bodyEnd) return;
                if (chead.mid(4, 4) == "data" && csize > 16
                        && csize - 16 <= kMaxValueBytes) {
                    if (!file.seek(child + 8)) return;
                    const QByteArray flags = file.read(8);
                    const QByteArray value = file.read(csize - 16);
                    const quint32 dataType = flags.size() == 8
                        ? be32(flags, 0) & 0xFFFFFF : 1;
                    if (type == "gnre") {
                        // uint16, ID3v1 index + 1.
                        if (value.size() >= 2) {
                            const int id = ((quint8(value[0]) << 8)
                                            | quint8(value[1])) - 1;
                            addValue(out.indexedGenres,
                                     TrackTags::genreNameForId(id));
                        }
                    } else {
                        QString text = dataType == 2
                            ? decodeUtf16(value, true)
                            : decodeTextBytes(value);
                        Field field = Field::Composer;
                        if (type == QByteArray("\xA9nam", 4))
                            field = Field::Title;
                        else if (type == QByteArray("\xA9" "ART", 4))
                            field = Field::Artist;
                        else if (type == "aART")
                            field = Field::AlbumArtist;
                        else if (type == QByteArray("\xA9" "alb", 4))
                            field = Field::Album;
                        else if (type == QByteArray("\xA9gen", 4))
                            field = Field::Genre;
                        for (const QString& part
                                 : text.split(QChar('\0')))
                            addField(out.tags, field, part);
                    }
                }
                child += csize;
            }
        }
        at += size;
    }
}

TrackTags::Tags fromMp4(QFile& file) {
    Mp4Tags out;
    walkMp4(file, 0, file.size(), 0, out);
    if (out.tags.genres.isEmpty()) out.tags.genres = out.indexedGenres;
    return out.tags;
}
} // namespace

namespace TrackTags {

QString genreNameForId(int id) {
    const int count = int(sizeof(kGenreNames) / sizeof(kGenreNames[0]));
    if (id < 0 || id >= count) return QString();
    return QString::fromLatin1(kGenreNames[id]);
}

QStringList parseGenreValue(const QString& raw) {
    QString value = cleanValue(raw);
    if (value.isEmpty()) return {};
    QStringList out;
    // "(17)", "(17)Refinement", "(17)(8)", "(RX)", "(CR)"; "((" is a
    // literal parenthesis, per the ID3v2 TCON rules.
    while (value.startsWith(QLatin1Char('('))) {
        if (value.startsWith(QStringLiteral("(("))) {
            value = value.mid(1);
            break;
        }
        const int close = value.indexOf(QLatin1Char(')'));
        if (close <= 1) break;
        const QString ref = value.mid(1, close - 1).trimmed();
        QString rest = value.mid(close + 1).trimmed();
        bool numeric = !ref.isEmpty();
        for (QChar c : ref) numeric = numeric && c.isDigit();
        QString mapped;
        if (numeric) mapped = genreNameForId(ref.toInt());
        else if (ref.compare(QStringLiteral("RX"),
                             Qt::CaseInsensitive) == 0)
            mapped = QStringLiteral("Remix");
        else if (ref.compare(QStringLiteral("CR"),
                             Qt::CaseInsensitive) == 0)
            mapped = QStringLiteral("Cover");
        else break; // "(Live)" etc. is a real genre name, keep it
        if (!rest.isEmpty() && !rest.startsWith(QLatin1Char('('))) {
            // Refinement: the text after the ref is the genre.
            addValue(out, rest);
            return out;
        }
        addValue(out, mapped);
        value = rest;
        if (value.isEmpty()) return out;
    }
    if (!out.isEmpty()) {
        if (!value.isEmpty()) addValue(out, value);
        return out;
    }
    // A bare number from a tagger that stored the ID3v1 index raw.
    bool numeric = true;
    for (QChar c : value) numeric = numeric && c.isDigit();
    if (numeric) {
        const QString mapped = genreNameForId(value.toInt());
        if (!mapped.isEmpty()) return {mapped};
    }
    return {value};
}

Display resolveDisplay(const Tags& tags, const QString& fallbackTitle,
                       const QString& fallbackArtist,
                       const QString& fallbackAlbum) {
    Display out;
    out.title = tags.title.isEmpty() ? fallbackTitle : tags.title;
    if (!tags.artists.isEmpty())
        out.artist = tags.artists.join(QStringLiteral(", "));
    else if (!tags.albumArtists.isEmpty())
        out.artist = tags.albumArtists.join(QStringLiteral(", "));
    else
        out.artist = fallbackArtist;
    out.albumArtist = tags.albumArtists.isEmpty()
        ? out.artist
        : tags.albumArtists.join(QStringLiteral(", "));
    out.album = tags.album.isEmpty() ? fallbackAlbum : tags.album;
    return out;
}

Tags fromEmbedded(const QString& trackPath) {
    QFile file(trackPath);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray magic = file.read(12);
    if (magic.startsWith("OggS")) return fromOgg(file);
    if (magic.size() == 12 && magic.mid(8, 4) == "WAVE"
            && (magic.startsWith("RIFF") || magic.startsWith("RIFX")
                || magic.startsWith("RF64")))
        return fromWav(file);
    if (magic.startsWith("ID3")) {
        Tags tags = fromId3(file);
        addId3v1(file, tags);
        return tags;
    }
    if (magic.startsWith("fLaC")) return fromFlac(file);
    // MP4 family: first box is usually ftyp, but moov-first is legal;
    // the box walk validates sizes before trusting anything.
    if (magic.size() >= 8
            && (magic.mid(4, 4) == "ftyp" || magic.mid(4, 4) == "moov"
                || magic.mid(4, 4) == "free" || magic.mid(4, 4) == "skip"
                || magic.mid(4, 4) == "mdat"))
        return fromMp4(file);
    // No ID3v2/FLAC/MP4 header: an ID3v1 trailer may still carry
    // title/artist/album/genre (old MP3s). Anything else is
    // honestly untagged here and the caller uses filename/folder.
    Tags tags;
    addId3v1(file, tags);
    return tags;
}

} // namespace TrackTags
