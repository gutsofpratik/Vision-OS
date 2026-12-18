#include "tracktags.h"

#include <QFile>
#include <QStringDecoder>

namespace {
// Caps: a genre/composer value is a name, not a document. Anything
// past these is a corrupt tag; reads stay bounded whatever a header
// claims, and the scan never loads audio or cover art.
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
void addTextFrame(TrackTags::Tags& tags, bool genre,
                  const QByteArray& body) {
    if (body.isEmpty() || body.size() > kMaxValueBytes) return;
    const QString text = decodeId3Text(body.mid(1), quint8(body[0]));
    for (const QString& value : text.split(QChar('\0'))) {
        if (genre) addGenre(tags, value);
        else addValue(tags.composers, value);
    }
}

// ---- ID3v2 -------------------------------------------------------------
// Seek-walk the frames: only TCON/TCOM bodies are read, everything
// else (cover art included) is skipped by seeking. A tag with the
// unsynchronisation flag cannot be seek-walked (stuffed zero bytes
// shift every offset), so that rare case reads + de-stuffs the tag
// in memory, capped like the lyrics parser.
TrackTags::Tags fromId3(QFile& file) {
    TrackTags::Tags tags;
    file.seek(0);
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
    const qint64 tagEnd = qMin<qint64>(10 + tagSize, file.size());

    QByteArray memory; // de-stuffed tag body, unsync case only
    qint64 at = 10;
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
        const bool genre = id == QStringLiteral("TCON")
                        || id == QStringLiteral("TCO");
        const bool composer = id == QStringLiteral("TCOM")
                           || id == QStringLiteral("TCM");
        if ((genre || composer) && frameSize > 0
                && frameSize <= kMaxValueBytes) {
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
                addTextFrame(tags, genre, body);
            }
        }
        at = bodyAt + frameSize;
    }
    return tags;
}

// ID3v1 trailer: 128 bytes, "TAG" + ... + genre byte (255 = none).
// Fallback only, when no ID3v2 genre was found; no composer exists.
void addId3v1Genre(QFile& file, TrackTags::Tags& tags) {
    if (!tags.genres.isEmpty() || file.size() < 128) return;
    if (!file.seek(file.size() - 128)) return;
    const QByteArray trailer = file.read(128);
    if (trailer.size() < 128 || !trailer.startsWith("TAG")) return;
    const int id = quint8(trailer[127]);
    if (id != 255) addValue(tags.genres,
                            TrackTags::genreNameForId(id));
}

// ---- FLAC Vorbis comments ---------------------------------------------
TrackTags::Tags fromFlac(QFile& file) {
    TrackTags::Tags tags;
    file.seek(4); // past "fLaC"
    for (int block = 0; block < 64; ++block) {
        const QByteArray head = file.read(4);
        if (head.size() < 4) return tags;
        const bool last = quint8(head[0]) & 0x80;
        const int type = quint8(head[0]) & 0x7F;
        const qint64 length = (qint64(quint8(head[1])) << 16)
                            | (qint64(quint8(head[2])) << 8)
                            | quint8(head[3]);
        if (type == 4) { // Vorbis comment
            if (length > kMaxTagBytes) return tags;
            const QByteArray body = file.read(length);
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
                        if (key == QStringLiteral("GENRE"))
                            addGenre(tags, entry.mid(eq + 1));
                        else if (key == QStringLiteral("COMPOSER"))
                            addValue(tags.composers, entry.mid(eq + 1));
                    }
                }
                pos += int(entryLen);
            }
            return tags;
        }
        if (!file.seek(file.pos() + length) || last) return tags;
    }
    return tags;
}

// ---- MP4/M4A ©gen / gnre / ©wrt ---------------------------------------
// Seek-walk boxes to moov/udta/meta/ilst; mdat is skipped by seeking.
// © is 0xA9 in the box type. A custom ©gen beats the gnre index.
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
        } else if (type == QByteArray("\xA9gen", 4)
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
                        for (const QString& part
                                 : text.split(QChar('\0'))) {
                            if (type == QByteArray("\xA9gen", 4))
                                addGenre(out.tags, part);
                            else
                                addValue(out.tags.composers, part);
                        }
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

Tags fromEmbedded(const QString& trackPath) {
    QFile file(trackPath);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray magic = file.read(8);
    if (magic.startsWith("ID3")) {
        Tags tags = fromId3(file);
        addId3v1Genre(file, tags);
        return tags;
    }
    if (magic.startsWith("fLaC")) return fromFlac(file);
    // MP4 family: first box is usually ftyp, but moov-first is legal;
    // the box walk validates sizes before trusting anything.
    if (magic.size() == 8
            && (magic.mid(4, 4) == "ftyp" || magic.mid(4, 4) == "moov"
                || magic.mid(4, 4) == "free" || magic.mid(4, 4) == "skip"
                || magic.mid(4, 4) == "mdat"))
        return fromMp4(file);
    // No ID3v2/FLAC/MP4 header: an ID3v1 trailer may still carry a
    // genre (old MP3s). Anything else is honestly untagged here.
    Tags tags;
    addId3v1Genre(file, tags);
    return tags;
}

} // namespace TrackTags
