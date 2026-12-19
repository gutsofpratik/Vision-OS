#include "tageditor.h"
#include "tracktags.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QVector>

namespace {
// Same caps the reader applies (src/tracktags.cpp): a value past
// these would be truncated on the next scan, so the editor
// refuses it up front instead of writing what will not read back.
constexpr int kMaxValueChars = 200;
constexpr int kMaxValues = 16;
constexpr qint64 kMaxTagBytes = 64 * 1024 * 1024; // unsync de-stuff cap
constexpr int kPaddingHeadroom = 1024;

QString cleanValue(const QString& raw) {
    QString out;
    bool pendingSpace = false;
    for (QChar c : raw) {
        if (c == QChar('\0')) break;
        if (c.isSpace()) { pendingSpace = !out.isEmpty(); continue; }
        if (pendingSpace) { out += QLatin1Char(' '); pendingSpace = false; }
        out += c;
    }
    return out;
}

QStringList cleanList(const QStringList& raw) {
    QStringList out;
    for (const QString& value : raw) {
        const QString cleaned = cleanValue(value);
        if (cleaned.isEmpty()) continue;
        bool seen = false;
        for (const QString& existing : out)
            if (existing.compare(cleaned, Qt::CaseInsensitive) == 0)
                seen = true;
        if (!seen) out.append(cleaned);
    }
    return out;
}

quint32 be32(const QByteArray& b, int at) {
    return (quint32(quint8(b[at])) << 24)
         | (quint32(quint8(b[at + 1])) << 16)
         | (quint32(quint8(b[at + 2])) << 8) | quint32(quint8(b[at + 3]));
}
quint32 le32(const QByteArray& b, int at) {
    return quint32(quint8(b[at])) | (quint32(quint8(b[at + 1])) << 8)
         | (quint32(quint8(b[at + 2])) << 16)
         | (quint32(quint8(b[at + 3])) << 24);
}
void appendBe32(QByteArray& b, quint32 v) {
    b += char(v >> 24); b += char(v >> 16);
    b += char(v >> 8); b += char(v);
}
void appendLe32(QByteArray& b, quint32 v) {
    b += char(v); b += char(v >> 8);
    b += char(v >> 16); b += char(v >> 24);
}
void appendSyncsafe(QByteArray& b, quint32 v) {
    b += char((v >> 21) & 0x7F); b += char((v >> 14) & 0x7F);
    b += char((v >> 7) & 0x7F); b += char(v & 0x7F);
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
QString decodeId3Text(const QByteArray& bytes, int encoding) {
    switch (encoding) {
    case 0: return QString::fromLatin1(bytes);
    case 1:
        if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFF
                && quint8(bytes[1]) == 0xFE)
            return decodeUtf16(bytes.mid(2), false);
        if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFE
                && quint8(bytes[1]) == 0xFF)
            return decodeUtf16(bytes.mid(2), true);
        return decodeUtf16(bytes, true);
    case 2: return decodeUtf16(bytes, true);
    default: return QString::fromUtf8(bytes);
    }
}

// Stream-copy [from, to) of `in` into `out`; false on any short
// read/write so a truncated copy never commits.
bool copyRange(QFile& in, QSaveFile& out, qint64 from, qint64 to) {
    if (!in.seek(from)) return false;
    qint64 left = to - from;
    char buffer[64 * 1024];
    while (left > 0) {
        const qint64 want = qMin<qint64>(left, sizeof(buffer));
        const qint64 got = in.read(buffer, want);
        if (got <= 0) return false;
        if (out.write(buffer, got) != got) return false;
        left -= got;
    }
    return true;
}
bool writeAll(QSaveFile& out, const QByteArray& bytes) {
    return bytes.isEmpty() || out.write(bytes) == bytes.size();
}

// The real file to replace: a symlink edits its target (renaming
// over the link itself would silently detach it).
QString targetPath(const QString& path, QString& error) {
    const QFileInfo info(path);
    if (!info.exists()) {
        error = QStringLiteral("That file no longer exists.");
        return {};
    }
    if (!info.isFile()) {
        error = QStringLiteral("That is not a file.");
        return {};
    }
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? path : canonical;
}

QString validateFields(const TagEditor::Fields& f) {
    auto checkOne = [](const QString& value,
                       const char* label) -> QString {
        if (value.size() > kMaxValueChars)
            return QStringLiteral(
                "%1 is longer than %2 characters, which is all "
                "the library reads back. Shorten it and save again.")
                .arg(QString::fromLatin1(label))
                .arg(kMaxValueChars);
        return {};
    };
    auto checkList = [&](const QStringList& values,
                         const char* label) -> QString {
        if (values.size() > kMaxValues)
            return QStringLiteral(
                "More than %1 %2 values: the library reads at "
                "most %1. Remove some and save again.")
                .arg(kMaxValues)
                .arg(QString::fromLatin1(label));
        for (const QString& value : values) {
            const QString error = checkOne(value, label);
            if (!error.isEmpty()) return error;
        }
        return {};
    };
    QString error = checkOne(f.title, "The title");
    if (error.isEmpty()) error = checkList(f.artists, "artist");
    if (error.isEmpty())
        error = checkList(f.albumArtists, "album artist");
    if (error.isEmpty()) error = checkOne(f.album, "The album");
    if (error.isEmpty()) error = checkList(f.genres, "genre");
    if (error.isEmpty()) error = checkList(f.composers, "composer");
    return error;
}

// ---- ID3v1 trailer ---------------------------------------------------
struct Id3v1 {
    bool present = false;
    QByteArray raw; // 128 bytes when present
    TagEditor::Fields fields;
};

Id3v1 readId3v1(QFile& file) {
    Id3v1 out;
    if (file.size() < 128 || !file.seek(file.size() - 128)) return out;
    const QByteArray trailer = file.read(128);
    if (trailer.size() < 128 || !trailer.startsWith("TAG")) return out;
    out.present = true;
    out.raw = trailer;
    auto field = [&trailer](int at) {
        return cleanValue(QString::fromLatin1(trailer.mid(at, 30)));
    };
    out.fields.title = field(3);
    const QString artist = field(33);
    if (!artist.isEmpty()) out.fields.artists = {artist};
    out.fields.album = field(63);
    const int genreId = quint8(trailer[127]);
    if (genreId != 255) {
        const QString genre = TrackTags::genreNameForId(genreId);
        if (!genre.isEmpty()) out.fields.genres = {genre};
    }
    return out;
}

// Trailer updated to match the edited fields (year/comment/track
// bytes preserved): a cleared field must stay cleared, not be
// refilled from the trailer on the next scan.
QByteArray updatedId3v1(const QByteArray& raw,
                        const TagEditor::Fields& f) {
    if (raw.size() != 128) return raw;
    QByteArray out = raw;
    auto put = [&out](int at, const QString& value) {
        const QByteArray latin = value.left(30).toLatin1();
        for (int i = 0; i < 30; ++i)
            out[at + i] = i < latin.size() ? latin[i] : '\0';
    };
    put(3, f.title);
    put(33, f.artists.isEmpty() ? QString() : f.artists.first());
    put(63, f.album);
    int genreByte = 255;
    if (f.genres.size() == 1) {
        for (int id = 0; id < 256; ++id)
            if (TrackTags::genreNameForId(id).compare(
                    f.genres.first(), Qt::CaseInsensitive) == 0) {
                genreByte = id;
                break;
            }
    }
    out[127] = char(genreByte);
    return out;
}

// Reader-style gap fill: v2 values win, the trailer fills only
// the fields v2 left empty (src/tracktags.cpp addId3v1).
void gapFillFromV1(TagEditor::Fields& fields, const Id3v1& v1) {
    if (!v1.present) return;
    if (fields.title.isEmpty()) fields.title = v1.fields.title;
    if (fields.artists.isEmpty()) fields.artists = v1.fields.artists;
    if (fields.album.isEmpty()) fields.album = v1.fields.album;
    if (fields.genres.isEmpty()) fields.genres = v1.fields.genres;
}

// ---- ID3v2 -----------------------------------------------------------
struct PreservedFrame {
    qint64 offset = 0; // in the file, or in `memory` when unsync
    qint64 size = 0;   // header + body
    int headerSize = 10;
    quint8 flagByte2 = 0;
};

struct ParsedId3 {
    bool ok = false;
    QString error;
    int major = 4;
    int revision = 0;
    qint64 tagBodySize = 0;  // old tag body (padding included)
    qint64 audioStart = 0;   // first byte after tag (+ footer)
    QByteArray memory;       // de-stuffed body, unsync tags only
    QVector<PreservedFrame> preserved;
    TagEditor::Fields fields;
};

QString editedFrameId(int major, int fieldIndex) {
    // fieldIndex: 0 title, 1 artist, 2 album artist, 3 album,
    // 4 genre, 5 composer.
    static const char* const v2[] = {"TT2", "TP1", "TP2",
                                     "TAL", "TCO", "TCM"};
    static const char* const v34[] = {"TIT2", "TPE1", "TPE2",
                                      "TALB", "TCON", "TCOM"};
    return QString::fromLatin1(major == 2 ? v2[fieldIndex]
                                          : v34[fieldIndex]);
}
int editedFieldIndex(const QString& id) {
    for (int major : {2, 3})
        for (int i = 0; i < 6; ++i)
            if (id == editedFrameId(major, i)) return i;
    return -1;
}

void addDecodedValue(TagEditor::Fields& fields, int fieldIndex,
                     const QString& raw) {
    const QString value = cleanValue(raw);
    if (value.isEmpty()) return;
    switch (fieldIndex) {
    case 0:
        if (fields.title.isEmpty()) fields.title = value;
        break;
    case 1: fields.artists = cleanList(fields.artists + QStringList{value}); break;
    case 2: fields.albumArtists = cleanList(fields.albumArtists + QStringList{value}); break;
    case 3:
        if (fields.album.isEmpty()) fields.album = value;
        break;
    case 4:
        for (const QString& genre : TrackTags::parseGenreValue(value))
            fields.genres = cleanList(fields.genres + QStringList{genre});
        break;
    case 5: fields.composers = cleanList(fields.composers + QStringList{value}); break;
    }
}

ParsedId3 parseId3(QFile& file, qint64 base = 0) {
    ParsedId3 out;
    file.seek(base);
    const QByteArray head = file.read(10);
    if (head.size() < 10 || !head.startsWith("ID3")) {
        out.error = QStringLiteral("No ID3v2 tag where one was "
                                   "expected in the file.");
        return out;
    }
    out.major = quint8(head[3]);
    out.revision = quint8(head[4]);
    if (out.major < 2 || out.major > 4) {
        out.error = QStringLiteral(
            "ID3v2.%1 tags are not editable here.").arg(out.major);
        return out;
    }
    const quint8 flags = quint8(head[5]);
    qint64 tagSize = 0;
    for (int i = 6; i < 10; ++i) {
        if (quint8(head[i]) & 0x80) {
            out.error = QStringLiteral(
                "The ID3 tag header is corrupt, so it will not "
                "be rewritten.");
            return out;
        }
        tagSize = (tagSize << 7) | (quint8(head[i]) & 0x7F);
    }
    const bool footer = out.major == 4 && (flags & 0x10);
    out.tagBodySize = tagSize;
    out.audioStart = base + 10 + tagSize + (footer ? 10 : 0);
    if (out.audioStart > file.size()) {
        out.error = QStringLiteral(
            "The ID3 tag claims more bytes than the file has, "
            "so it will not be rewritten.");
        return out;
    }

    const bool unsync = flags & 0x80;
    qint64 at = base + 10;      // file offset, or memory offset
    qint64 limit = base + 10 + tagSize;
    if (unsync) {
        if (tagSize > kMaxTagBytes) {
            out.error = QStringLiteral(
                "That ID3 tag is too large to rewrite safely.");
            return out;
        }
        const QByteArray raw = file.read(tagSize);
        if (raw.size() != tagSize) {
            out.error = QStringLiteral("Could not read the ID3 tag.");
            return out;
        }
        out.memory.reserve(raw.size());
        for (int i = 0; i < raw.size(); ++i) {
            out.memory += raw[i];
            if (quint8(raw[i]) == 0xFF && i + 1 < raw.size()
                    && raw[i + 1] == '\0')
                ++i;
        }
        at = 0;
        limit = out.memory.size();
    }
    auto readAt = [&](qint64 pos, qint64 count) -> QByteArray {
        if (!out.memory.isEmpty() || unsync)
            return out.memory.mid(int(pos), int(count));
        if (!file.seek(pos)) return {};
        return file.read(count);
    };

    if ((flags & 0x40) && out.major >= 3) { // extended header: dropped
        const QByteArray extHead = readAt(at, 4);
        if (extHead.size() < 4) {
            out.error = QStringLiteral(
                "The ID3 extended header is truncated, so the "
                "tag will not be rewritten.");
            return out;
        }
        qint64 ext = 0;
        if (out.major == 4) {
            for (int i = 0; i < 4; ++i) {
                if (quint8(extHead[i]) & 0x80) { ext = -1; break; }
                ext = (ext << 7) | (quint8(extHead[i]) & 0x7F);
            }
        } else {
            ext = qint64(be32(extHead, 0)) + 4;
        }
        if (ext < 4 || at + ext > limit) {
            out.error = QStringLiteral(
                "The ID3 extended header is corrupt, so the tag "
                "will not be rewritten.");
            return out;
        }
        at += ext;
    }

    const int headerSize = out.major == 2 ? 6 : 10;
    for (int frames = 0; frames < 4096 && at + headerSize <= limit;
         ++frames) {
        const QByteArray fh = readAt(at, headerSize);
        if (fh.size() < headerSize) break;
        const QString id = QString::fromLatin1(
            fh.left(out.major == 2 ? 3 : 4));
        bool allZero = true;
        for (char c : fh) if (c != '\0') allZero = false;
        if (allZero) break; // padding
        bool validId = true;
        for (QChar c : id)
            if (!((c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
                  || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))))
                validId = false;
        if (!validId) {
            out.error = QStringLiteral(
                "The ID3 tag contains a frame this editor cannot "
                "account for, so it will not be rewritten (no "
                "data is dropped silently).");
            return out;
        }
        qint64 frameSize = 0;
        quint8 flagByte2 = 0;
        if (out.major == 2) {
            frameSize = (qint64(quint8(fh[3])) << 16)
                      | (qint64(quint8(fh[4])) << 8) | quint8(fh[5]);
        } else {
            flagByte2 = quint8(fh[9]);
            if (out.major == 4) {
                for (int i = 0; i < 4; ++i) {
                    if (quint8(fh[4 + i]) & 0x80) {
                        out.error = QStringLiteral(
                            "An ID3 frame size is corrupt, so the "
                            "tag will not be rewritten.");
                        return out;
                    }
                    frameSize = (frameSize << 7)
                              | (quint8(fh[4 + i]) & 0x7F);
                }
            } else {
                frameSize = be32(fh, 4);
            }
        }
        const qint64 bodyAt = at + headerSize;
        if (bodyAt + frameSize > limit) {
            out.error = QStringLiteral(
                "An ID3 frame runs past the end of the tag, so "
                "it will not be rewritten.");
            return out;
        }
        const int fieldIndex = editedFieldIndex(id);
        if (fieldIndex >= 0) {
            // An edited frame we cannot read (compressed /
            // encrypted) would show as empty in the sheet and
            // saving would destroy it: refuse instead.
            bool unreadable = false;
            qint64 skip = 0;
            if (out.major == 3) {
                if (flagByte2 & 0xC0) unreadable = true;
                if (flagByte2 & 0x20) skip += 1;
            } else if (out.major == 4) {
                if (flagByte2 & 0x0C) unreadable = true;
                if (flagByte2 & 0x40) skip += 1;
                if (flagByte2 & 0x01) skip += 4;
            }
            if (unreadable) {
                out.error = QStringLiteral(
                    "One of the editable ID3 frames is compressed "
                    "or encrypted, so this tag will not be "
                    "rewritten.");
                return out;
            }
            if (frameSize > skip && frameSize <= kMaxTagBytes) {
                QByteArray body = readAt(bodyAt + skip,
                                         frameSize - skip);
                if (out.major == 4 && (flagByte2 & 0x02) && !unsync) {
                    QByteArray clean;
                    clean.reserve(body.size());
                    for (int i = 0; i < body.size(); ++i) {
                        clean += body[i];
                        if (quint8(body[i]) == 0xFF
                                && i + 1 < body.size()
                                && body[i + 1] == '\0')
                            ++i;
                    }
                    body = clean;
                }
                if (!body.isEmpty()) {
                    const QString text = decodeId3Text(
                        body.mid(1), quint8(body[0]));
                    for (const QString& value
                         : text.split(QChar('\0')))
                        addDecodedValue(out.fields, fieldIndex, value);
                }
            }
        } else {
            PreservedFrame frame;
            frame.offset = at;
            frame.size = headerSize + frameSize;
            frame.headerSize = headerSize;
            frame.flagByte2 = flagByte2;
            out.preserved.append(frame);
        }
        at = bodyAt + frameSize;
    }
    out.ok = true;
    return out;
}

QByteArray encodeId3Frame(int major, int fieldIndex,
                          const QStringList& values) {
    if (values.isEmpty()) return {};
    QByteArray body;
    if (major == 4) {
        body += char(3); // UTF-8
        body += values.join(QChar('\0')).toUtf8();
    } else {
        body += char(1); // UTF-16 with BOM (v2.2/v2.3 have no UTF-8)
        body += char(0xFF); body += char(0xFE);
        const QString joined = values.join(QChar('\0'));
        for (char16_t unit : joined.toStdU16String()) {
            body += char(unit & 0xFF);
            body += char(unit >> 8);
        }
    }
    QByteArray frame = editedFrameId(major, fieldIndex).toLatin1();
    if (major == 2) {
        const quint32 size = quint32(body.size());
        frame += char(size >> 16); frame += char(size >> 8);
        frame += char(size);
    } else if (major == 4) {
        appendSyncsafe(frame, quint32(body.size()));
        frame += char(0); frame += char(0);
    } else {
        appendBe32(frame, quint32(body.size()));
        frame += char(0); frame += char(0);
    }
    frame += body;
    return frame;
}

QByteArray editedId3Frames(int major, const TagEditor::Fields& f) {
    QByteArray out;
    out += encodeId3Frame(major, 0,
        f.title.isEmpty() ? QStringList{} : QStringList{f.title});
    out += encodeId3Frame(major, 1, f.artists);
    out += encodeId3Frame(major, 2, f.albumArtists);
    out += encodeId3Frame(major, 3,
        f.album.isEmpty() ? QStringList{} : QStringList{f.album});
    out += encodeId3Frame(major, 4, f.genres);
    out += encodeId3Frame(major, 5, f.composers);
    return out;
}

// ---- FLAC ------------------------------------------------------------
struct FlacBlock {
    int type = 0;
    qint64 offset = 0; // header offset
    qint64 length = 0; // body length
};
struct ParsedFlac {
    bool ok = false;
    QString error;
    QVector<FlacBlock> blocks;
    int commentIndex = -1;
    qint64 audioStart = 0;
    QByteArray vendor;
    QVector<QByteArray> preservedEntries; // raw KEY=value bytes
    TagEditor::Fields fields;
};

int vorbisFieldIndex(const QString& keyUpper) {
    if (keyUpper == QStringLiteral("TITLE")) return 0;
    if (keyUpper == QStringLiteral("ARTIST")) return 1;
    if (keyUpper == QStringLiteral("ALBUMARTIST")
            || keyUpper == QStringLiteral("ALBUM ARTIST")
            || keyUpper == QStringLiteral("ALBUM_ARTIST"))
        return 2;
    if (keyUpper == QStringLiteral("ALBUM")) return 3;
    if (keyUpper == QStringLiteral("GENRE")) return 4;
    if (keyUpper == QStringLiteral("COMPOSER")) return 5;
    return -1;
}

ParsedFlac parseFlac(QFile& file) {
    ParsedFlac out;
    file.seek(0);
    if (file.read(4) != "fLaC") {
        out.error = QStringLiteral("Not a native FLAC file.");
        return out;
    }
    qint64 at = 4;
    bool last = false;
    for (int i = 0; i < 256 && !last; ++i) {
        if (!file.seek(at)) break;
        const QByteArray head = file.read(4);
        if (head.size() < 4) break;
        last = quint8(head[0]) & 0x80;
        FlacBlock block;
        block.type = quint8(head[0]) & 0x7F;
        block.offset = at;
        block.length = (qint64(quint8(head[1])) << 16)
                     | (qint64(quint8(head[2])) << 8) | quint8(head[3]);
        if (at + 4 + block.length > file.size()) {
            out.error = QStringLiteral(
                "A FLAC metadata block runs past the end of the "
                "file, so it will not be rewritten.");
            return out;
        }
        if (block.type == 4 && out.commentIndex < 0)
            out.commentIndex = int(out.blocks.size());
        out.blocks.append(block);
        at += 4 + block.length;
    }
    if (!last || out.blocks.isEmpty() || out.blocks.first().type != 0
            || out.blocks.first().length != 34) {
        out.error = QStringLiteral(
            "The FLAC metadata chain is corrupt, so it will not "
            "be rewritten.");
        return out;
    }
    out.audioStart = at;
    if (out.commentIndex >= 0) {
        const FlacBlock& block = out.blocks[out.commentIndex];
        if (block.length > kMaxTagBytes) {
            out.error = QStringLiteral(
                "That FLAC comment block is too large to rewrite "
                "safely.");
            return out;
        }
        file.seek(block.offset + 4);
        const QByteArray body = file.read(block.length);
        if (body.size() != block.length || body.size() < 8) {
            out.error = QStringLiteral(
                "The FLAC comment block is truncated, so it will "
                "not be rewritten.");
            return out;
        }
        int pos = 0;
        const quint32 vendorLen = le32(body, pos); pos += 4;
        if (pos + qint64(vendorLen) + 4 > body.size()) {
            out.error = QStringLiteral(
                "The FLAC comment block is corrupt, so it will "
                "not be rewritten.");
            return out;
        }
        out.vendor = body.mid(pos, int(vendorLen));
        pos += int(vendorLen);
        const quint32 count = le32(body, pos); pos += 4;
        for (quint32 i = 0; i < count; ++i) {
            if (pos + 4 > body.size()) {
                out.error = QStringLiteral(
                    "The FLAC comment block is corrupt, so it "
                    "will not be rewritten.");
                return out;
            }
            const quint32 entryLen = le32(body, pos); pos += 4;
            if (pos + qint64(entryLen) > body.size()) {
                out.error = QStringLiteral(
                    "The FLAC comment block is corrupt, so it "
                    "will not be rewritten.");
                return out;
            }
            const QByteArray entry = body.mid(pos, int(entryLen));
            pos += int(entryLen);
            const int eq = entry.indexOf('=');
            const QString key = eq > 0
                ? QString::fromUtf8(entry.left(eq)).toUpper()
                : QString();
            const int fieldIndex = vorbisFieldIndex(key);
            if (fieldIndex >= 0) {
                addDecodedValue(out.fields, fieldIndex,
                                QString::fromUtf8(entry.mid(eq + 1)));
            } else {
                // Unknown entries (LYRICS, DATE, pictures, ...)
                // survive byte-for-byte, even keyless ones.
                out.preservedEntries.append(entry);
            }
        }
        if (pos != body.size()) {
            out.error = QStringLiteral(
                "The FLAC comment block has trailing bytes this "
                "editor cannot account for, so it will not be "
                "rewritten.");
            return out;
        }
    }
    out.ok = true;
    return out;
}

QByteArray flacCommentBody(const ParsedFlac& parsed,
                           const TagEditor::Fields& f) {
    QVector<QByteArray> entries = parsed.preservedEntries;
    auto add = [&entries](const char* key, const QStringList& values) {
        for (const QString& value : values)
            entries.append(QByteArray(key) + '='
                           + value.toUtf8());
    };
    add("TITLE", f.title.isEmpty() ? QStringList{}
                                   : QStringList{f.title});
    add("ARTIST", f.artists);
    add("ALBUMARTIST", f.albumArtists);
    add("ALBUM", f.album.isEmpty() ? QStringList{}
                                   : QStringList{f.album});
    add("GENRE", f.genres);
    add("COMPOSER", f.composers);
    QByteArray body;
    appendLe32(body, quint32(parsed.vendor.size()));
    body += parsed.vendor;
    appendLe32(body, quint32(entries.size()));
    for (const QByteArray& entry : entries) {
        appendLe32(body, quint32(entry.size()));
        body += entry;
    }
    return body;
}

// ---- WAV (RIFF) ------------------------------------------------
// Tags live in an "id3 " chunk (what taggers write; the reader
// walks the same chunks and LIST INFO gap-fills title/artist/
// album). Editing rewrites that chunk in place in the chunk
// list — inserted before "data" when absent — and syncs the
// LIST INFO INAM/IART/IPRD entries so a cleared field is not
// refilled from INFO on the next scan. Every other chunk
// (fmt, data, fact, bext, unknown) is copied byte-for-byte and
// the RIFF size is recomputed. RIFX (big-endian) and RF64 are
// refused: their size fields are not the plain RIFF ones.
struct WavChunk {
    QByteArray id;      // 4 bytes
    qint64 offset = 0;  // chunk header offset
    qint64 size = 0;    // body size, pad byte excluded
};
struct ParsedWav {
    bool ok = false;
    QString error;
    QVector<WavChunk> chunks;
    int id3Index = -1;
    int listIndex = -1; // LIST INFO chunk
    int dataIndex = -1;
    ParsedId3 id3;      // valid when id3Index >= 0
    TagEditor::Fields infoFields; // LIST INFO gap-fill values
};
ParsedWav parseWav(QFile& file) {
    ParsedWav out;
    file.seek(0);
    const QByteArray head = file.read(12);
    if (head.size() < 12 || !head.startsWith("RIFF")
            || head.mid(8, 4) != "WAVE") {
        out.error = QStringLiteral(
            "That WAV file's RIFF header could not be "
            "understood, so it will not be rewritten.");
        return out;
    }
    qint64 at = 12;
    while (at + 8 <= file.size()) {
        file.seek(at);
        const QByteArray ch = file.read(8);
        if (ch.size() < 8) break;
        WavChunk chunk;
        chunk.id = ch.left(4);
        chunk.offset = at;
        chunk.size = le32(ch, 4);
        if (at + 8 + chunk.size > file.size()) {
            out.error = QStringLiteral(
                "A WAV chunk claims more bytes than the file "
                "has, so it will not be rewritten.");
            return out;
        }
        const int index = int(out.chunks.size());
        if ((chunk.id == "id3 " || chunk.id == "ID3 ")
                && out.id3Index < 0)
            out.id3Index = index;
        if (chunk.id == "data" && out.dataIndex < 0)
            out.dataIndex = index;
        if (chunk.id == "LIST" && chunk.size >= 4
                && out.listIndex < 0) {
            file.seek(at + 8);
            if (file.read(4) == "INFO") out.listIndex = index;
        }
        out.chunks.append(chunk);
        at += 8 + chunk.size + (chunk.size & 1);
        if (out.chunks.size() > 4096) {
            out.error = QStringLiteral(
                "That WAV file has too many chunks to rewrite "
                "safely.");
            return out;
        }
    }
    if (out.dataIndex < 0) {
        out.error = QStringLiteral(
            "That WAV file has no audio data chunk, so it "
            "will not be rewritten.");
        return out;
    }
    if (out.id3Index >= 0) {
        const WavChunk& chunk = out.chunks[out.id3Index];
        out.id3 = parseId3(file, chunk.offset + 8);
        if (!out.id3.ok) { out.error = out.id3.error; return out; }
        if (out.id3.audioStart > chunk.offset + 8 + chunk.size) {
            out.error = QStringLiteral(
                "The ID3 tag inside that WAV file claims more "
                "bytes than its chunk has, so it will not be "
                "rewritten.");
            return out;
        }
    }
    if (out.listIndex >= 0) {
        const WavChunk& chunk = out.chunks[out.listIndex];
        file.seek(chunk.offset + 12);
        const QByteArray body = file.read(
            qMin<qint64>(chunk.size - 4, kMaxTagBytes));
        qint64 sub = 0;
        while (sub + 8 <= body.size()) {
            const QByteArray code = body.mid(int(sub), 4);
            const qint64 size = le32(body, int(sub) + 4);
            if (sub + 8 + size > body.size()) break;
            const QString value = cleanValue(QString::fromLatin1(
                body.mid(int(sub) + 8, int(size))));
            if (code == "INAM" && out.infoFields.title.isEmpty())
                out.infoFields.title = value;
            else if (code == "IART"
                     && out.infoFields.artists.isEmpty()
                     && !value.isEmpty())
                out.infoFields.artists = {value};
            else if (code == "IPRD"
                     && out.infoFields.album.isEmpty())
                out.infoFields.album = value;
            sub += 8 + size + (size & 1);
        }
    }
    out.ok = true;
    return out;
}
// The edited ID3 tag as standalone bytes (header + edited
// frames + preserved frames + padding), shared by the plain
// ID3 rewrite and the WAV id3-chunk rewrite. Preserved frames
// are read from `file` (or the de-stuffed memory) here, so the
// caller only streams the result.
QByteArray buildId3Tag(QFile& file, const ParsedId3& parsed,
                       const TagEditor::Fields& fields) {
    const QByteArray edited =
        editedId3Frames(parsed.major, fields);
    qint64 preservedSize = 0;
    for (const PreservedFrame& frame : parsed.preserved)
        preservedSize += frame.size;
    const qint64 bodySize = edited.size() + preservedSize;
    const qint64 paddedSize = bodySize <= parsed.tagBodySize
        ? parsed.tagBodySize
        : bodySize + kPaddingHeadroom;
    QByteArray out = QByteArrayLiteral("ID3");
    out += char(parsed.major);
    out += char(parsed.revision);
    out += char(0); // no unsync / extended header / footer
    appendSyncsafe(out, quint32(paddedSize));
    out += edited;
    for (const PreservedFrame& frame : parsed.preserved) {
        if (!parsed.memory.isEmpty()) {
            QByteArray bytes = parsed.memory.mid(
                int(frame.offset), int(frame.size));
            if (parsed.major == 4 && frame.headerSize == 10
                    && bytes.size() >= 10)
                bytes[9] = char(quint8(bytes[9]) & ~0x02);
            out += bytes;
        } else {
            file.seek(frame.offset);
            out += file.read(frame.size);
        }
    }
    out += QByteArray(int(paddedSize - bodySize), '\0');
    return out;
}
// LIST INFO body with INAM/IART/IPRD synced to the fields
// (other INFO entries preserved byte-for-byte).
QByteArray syncedInfoBody(QFile& file, const WavChunk& chunk,
                          const TagEditor::Fields& fields) {
    QByteArray out = QByteArrayLiteral("INFO");
    file.seek(chunk.offset + 12);
    const QByteArray body = file.read(
        qMin<qint64>(chunk.size - 4, kMaxTagBytes));
    qint64 sub = 0;
    while (sub + 8 <= body.size()) {
        const QByteArray code = body.mid(int(sub), 4);
        const qint64 size = le32(body, int(sub) + 4);
        if (sub + 8 + size > body.size()) break;
        if (code != "INAM" && code != "IART" && code != "IPRD")
            out += body.mid(int(sub),
                            int(8 + size + (size & 1)));
        sub += 8 + size + (size & 1);
    }
    auto addInfo = [&out](const char* code, const QString& value) {
        if (value.isEmpty()) return;
        QByteArray bytes = value.toLatin1();
        bytes += '\0';
        out += QByteArray(code, 4);
        appendLe32(out, quint32(bytes.size()));
        out += bytes;
        if (bytes.size() & 1) out += '\0';
    };
    addInfo("INAM", fields.title);
    addInfo("IART", fields.artists.join(QStringLiteral("; ")));
    addInfo("IPRD", fields.album);
    return out;
}

// ---- sniffing --------------------------------------------------------
enum class Kind { Id3, NewId3, Flac, Wav, Unsupported };

bool isMpegAudioHeader(const QByteArray& h) {
    if (h.size() < 4) return false;
    const quint32 v = be32(h, 0);
    if ((v >> 21) != 0x7FF) return false;          // frame sync
    if (((v >> 19) & 0x3) == 0x1) return false;    // version reserved
    if (((v >> 17) & 0x3) == 0) return false;      // layer reserved
    const quint32 bitrate = (v >> 12) & 0xF;
    if (bitrate == 0 || bitrate == 0xF) return false;
    if (((v >> 10) & 0x3) == 0x3) return false;    // sample rate res.
    return true;
}

Kind sniff(QFile& file, QString& reason) {
    file.seek(0);
    const QByteArray head = file.read(16);
    if (head.startsWith("ID3")) return Kind::Id3;
    if (head.startsWith("fLaC")) return Kind::Flac;
    if (head.startsWith("OggS")) {
        reason = QStringLiteral(
            "Ogg, Opus, Speex and FLAC-in-Ogg tags are read-only "
            "in Music for now, so this file cannot be retagged "
            "here.");
        return Kind::Unsupported;
    }
    if (head.startsWith("RIFF")) return Kind::Wav;
    if (head.startsWith("RIFX") || head.startsWith("RF64")) {
        reason = QStringLiteral(
            "Big-endian (RIFX) and RF64 WAV tags are read-only "
            "in Music for now, so this file cannot be "
            "retagged here.");
        return Kind::Unsupported;
    }
    if (head.size() >= 8 && head.mid(4, 4) == "ftyp") {
        reason = QStringLiteral(
            "MP4/M4A tags are read-only in Music for now, so "
            "this file cannot be retagged here.");
        return Kind::Unsupported;
    }
    if (isMpegAudioHeader(head)) return Kind::NewId3;
    reason = QStringLiteral(
        "Music does not recognise this file's tag format, so it "
        "cannot be retagged here.");
    return Kind::Unsupported;
}

bool commitSave(QSaveFile& out, const QString& target,
                QString& error) {
    out.setPermissions(QFileInfo(target).permissions());
    if (!out.commit()) {
        error = QStringLiteral("Could not save the tags: %1")
                    .arg(out.errorString());
        return false;
    }
    return true;
}

} // namespace

namespace TagEditor {

QStringList splitValues(const QString& text) {
    return cleanList(text.split(QLatin1Char(';')));
}
QString joinValues(const QStringList& values) {
    return values.join(QStringLiteral("; "));
}

Fields normalize(const Fields& fields) {
    Fields out;
    out.title = cleanValue(fields.title);
    out.artists = cleanList(fields.artists);
    out.albumArtists = cleanList(fields.albumArtists);
    out.album = cleanValue(fields.album);
    // Genre refs resolve to names: the reader displays the name
    // for "(17)"/"17" anyway, so writing the name is the honest
    // round trip.
    QStringList genres;
    for (const QString& genre : fields.genres)
        genres += TrackTags::parseGenreValue(cleanValue(genre));
    out.genres = cleanList(genres);
    out.composers = cleanList(fields.composers);
    return out;
}

Info inspect(const QString& path) {
    Info info;
    QString error;
    const QString target = targetPath(path, error);
    if (target.isEmpty()) { info.reason = error; return info; }
    QFile file(target);
    if (!file.open(QIODevice::ReadOnly)) {
        info.reason = QStringLiteral("Could not open the file: %1")
                          .arg(file.errorString());
        return info;
    }
    const QFileInfo fileInfo(target);
    info.size = fileInfo.size();
    info.mtimeMs = fileInfo.lastModified().toMSecsSinceEpoch();
    if (file.size() == 0) {
        info.reason = QStringLiteral("That file is empty.");
        return info;
    }
    QString reason;
    switch (sniff(file, reason)) {
    case Kind::Unsupported:
        info.reason = reason;
        return info;
    case Kind::Id3: {
        const ParsedId3 parsed = parseId3(file);
        if (!parsed.ok) { info.reason = parsed.error; return info; }
        info.supported = true;
        info.format = QStringLiteral("ID3v2.%1").arg(parsed.major);
        info.fields = parsed.fields;
        gapFillFromV1(info.fields, readId3v1(file));
        info.fields = normalize(info.fields);
        return info;
    }
    case Kind::NewId3: {
        info.supported = true;
        info.format = QStringLiteral("ID3v2.4 (new tag)");
        gapFillFromV1(info.fields, readId3v1(file));
        info.fields = normalize(info.fields);
        return info;
    }
    case Kind::Flac: {
        const ParsedFlac parsed = parseFlac(file);
        if (!parsed.ok) { info.reason = parsed.error; return info; }
        info.supported = true;
        info.format = QStringLiteral("FLAC Vorbis comment");
        info.fields = normalize(parsed.fields);
        return info;
    }
    case Kind::Wav: {
        const ParsedWav parsed = parseWav(file);
        if (!parsed.ok) { info.reason = parsed.error; return info; }
        info.supported = true;
        info.format = parsed.id3Index >= 0
            ? QStringLiteral("WAV ID3v2.%1").arg(parsed.id3.major)
            : QStringLiteral("WAV (new ID3 chunk)");
        info.fields = parsed.id3Index >= 0 ? parsed.id3.fields
                                           : TagEditor::Fields();
        // LIST INFO gap-fills, exactly as the reader does.
        if (info.fields.title.isEmpty())
            info.fields.title = parsed.infoFields.title;
        if (info.fields.artists.isEmpty())
            info.fields.artists = parsed.infoFields.artists;
        if (info.fields.album.isEmpty())
            info.fields.album = parsed.infoFields.album;
        info.fields = normalize(info.fields);
        return info;
    }
    }
    return info;
}

Result write(const QString& path, const Fields& rawFields,
             qint64 expectedSize, qint64 expectedMtimeMs) {
    Result result;
    const Fields fields = normalize(rawFields);
    const QString invalid = validateFields(fields);
    if (!invalid.isEmpty()) { result.error = invalid; return result; }

    QString error;
    const QString target = targetPath(path, error);
    if (target.isEmpty()) { result.error = error; return result; }
    const QFileInfo before(target);
    if ((expectedSize >= 0 && before.size() != expectedSize)
            || (expectedMtimeMs >= 0
                && before.lastModified().toMSecsSinceEpoch()
                       != expectedMtimeMs)) {
        result.error = QStringLiteral(
            "That file changed on disk since the sheet opened, "
            "so nothing was overwritten. Close the sheet and "
            "open it again to see the current tags.");
        return result;
    }
    QFile file(target);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Could not open the file: %1")
                           .arg(file.errorString());
        return result;
    }
    QString reason;
    const Kind kind = sniff(file, reason);
    if (kind == Kind::Unsupported) {
        result.error = reason;
        return result;
    }

    QSaveFile out(target);
    if (!out.open(QIODevice::WriteOnly)) {
        result.error = QStringLiteral(
            "Could not save the tags: %1").arg(out.errorString());
        return result;
    }
    auto fail = [&result, &out](const QString& message) {
        out.cancelWriting();
        result.error = message;
        return result;
    };

    if (kind == Kind::Flac) {
        const ParsedFlac parsed = parseFlac(file);
        if (!parsed.ok) return fail(parsed.error);
        const QByteArray comment = flacCommentBody(parsed, fields);
        // Block list with the comment replaced, or inserted
        // after STREAMINFO when the file had none.
        struct OutBlock { int type; qint64 offset; qint64 length;
                          bool isComment; };
        QVector<OutBlock> blocks;
        for (int i = 0; i < parsed.blocks.size(); ++i) {
            const FlacBlock& b = parsed.blocks[i];
            blocks.append({b.type, b.offset, b.length,
                           i == parsed.commentIndex});
            if (parsed.commentIndex < 0 && i == 0)
                blocks.append({4, -1, comment.size(), true});
        }
        if (!writeAll(out, QByteArrayLiteral("fLaC")))
            return fail(QStringLiteral("Could not save the tags: %1")
                            .arg(out.errorString()));
        for (int i = 0; i < blocks.size(); ++i) {
            const OutBlock& b = blocks[i];
            const qint64 length = b.isComment ? comment.size()
                                              : b.length;
            QByteArray head;
            head += char((i == blocks.size() - 1 ? 0x80 : 0)
                         | (b.type & 0x7F));
            head += char(length >> 16);
            head += char(length >> 8);
            head += char(length);
            if (!writeAll(out, head))
                return fail(QStringLiteral(
                    "Could not save the tags: %1")
                    .arg(out.errorString()));
            const bool copied = b.isComment
                ? writeAll(out, comment)
                : copyRange(file, out, b.offset + 4,
                            b.offset + 4 + b.length);
            if (!copied)
                return fail(QStringLiteral(
                    "Could not copy the file while saving tags; "
                    "the original is unchanged."));
        }
        if (!copyRange(file, out, parsed.audioStart, file.size()))
            return fail(QStringLiteral(
                "Could not copy the audio while saving tags; the "
                "original is unchanged."));
        result.format = QStringLiteral("FLAC Vorbis comment");
    } else if (kind == Kind::Wav) {
        const ParsedWav parsed = parseWav(file);
        if (!parsed.ok) return fail(parsed.error);
        ParsedId3 id3 = parsed.id3;
        if (parsed.id3Index < 0) {
            id3.ok = true;
            id3.major = 4;
        }
        const QByteArray tag = buildId3Tag(file, id3, fields);
        // Assemble the chunk list: id3 chunk replaced (or
        // inserted before data), LIST INFO synced, everything
        // else copied byte-for-byte. RIFF size recomputed.
        struct OutChunk { QByteArray id; qint64 offset;
                          qint64 size; QByteArray body; };
        QVector<OutChunk> chunks;
        for (int i = 0; i < parsed.chunks.size(); ++i) {
            const WavChunk& chunk = parsed.chunks[i];
            if (parsed.id3Index < 0 && i == parsed.dataIndex)
                chunks.append({QByteArrayLiteral("id3 "), -1,
                               tag.size(), tag});
            if (i == parsed.id3Index) {
                chunks.append({chunk.id, -1, tag.size(), tag});
            } else if (i == parsed.listIndex) {
                const QByteArray body =
                    syncedInfoBody(file, chunk, fields);
                chunks.append({chunk.id, -1, body.size(), body});
            } else {
                chunks.append({chunk.id, chunk.offset + 8,
                               chunk.size, {}});
            }
        }
        qint64 riffSize = 4;
        for (const OutChunk& chunk : chunks)
            riffSize += 8 + chunk.size + (chunk.size & 1);
        if (riffSize > 0xFFFFFFFFLL)
            return fail(QStringLiteral(
                "That WAV file is too large for a plain RIFF "
                "rewrite, so nothing was changed."));
        QByteArray head = QByteArrayLiteral("RIFF");
        appendLe32(head, quint32(riffSize));
        head += QByteArrayLiteral("WAVE");
        if (!writeAll(out, head))
            return fail(QStringLiteral(
                "Could not save the tags: %1")
                .arg(out.errorString()));
        for (const OutChunk& chunk : chunks) {
            QByteArray chunkHead = chunk.id;
            appendLe32(chunkHead, quint32(chunk.size));
            if (!writeAll(out, chunkHead))
                return fail(QStringLiteral(
                    "Could not save the tags: %1")
                    .arg(out.errorString()));
            const bool copied = chunk.offset < 0
                ? writeAll(out, chunk.body)
                : copyRange(file, out, chunk.offset,
                            chunk.offset + chunk.size);
            if (!copied)
                return fail(QStringLiteral(
                    "Could not copy the file while saving tags; "
                    "the original is unchanged."));
            if ((chunk.size & 1)
                    && !writeAll(out, QByteArray(1, '\0')))
                return fail(QStringLiteral(
                    "Could not save the tags: %1")
                    .arg(out.errorString()));
        }
        result.format = parsed.id3Index >= 0
            ? QStringLiteral("WAV ID3v2.%1").arg(id3.major)
            : QStringLiteral("WAV (new ID3 chunk)");
    } else {
        // ID3v2 rewrite, or a new v2.4 tag on untagged audio.
        ParsedId3 parsed;
        if (kind == Kind::Id3) {
            parsed = parseId3(file);
            if (!parsed.ok) return fail(parsed.error);
        } else {
            parsed.ok = true;
            parsed.major = 4;
            parsed.audioStart = 0;
        }
        const Id3v1 v1 = readId3v1(file);
        const QByteArray edited = editedId3Frames(parsed.major,
                                                  fields);
        qint64 preservedSize = 0;
        for (const PreservedFrame& frame : parsed.preserved)
            preservedSize += frame.size;
        const qint64 bodySize = edited.size() + preservedSize;
        // Fit the old tag's space when possible so the audio
        // offset (and file size) does not move; otherwise grow
        // with padding headroom for the next edit.
        const qint64 paddedSize = bodySize <= parsed.tagBodySize
            ? parsed.tagBodySize
            : bodySize + kPaddingHeadroom;
        QByteArray header = QByteArrayLiteral("ID3");
        header += char(parsed.major);
        header += char(parsed.revision);
        header += char(0); // no unsync / extended header / footer
        appendSyncsafe(header, quint32(paddedSize));
        if (!writeAll(out, header) || !writeAll(out, edited))
            return fail(QStringLiteral("Could not save the tags: %1")
                            .arg(out.errorString()));
        for (const PreservedFrame& frame : parsed.preserved) {
            if (!parsed.memory.isEmpty()) {
                QByteArray bytes = parsed.memory.mid(
                    int(frame.offset), int(frame.size));
                // The body was de-stuffed; a per-frame
                // unsynchronisation flag (v2.4) must not make a
                // reader de-stuff it a second time.
                if (parsed.major == 4 && frame.headerSize == 10)
                    bytes[9] = char(quint8(bytes[9]) & ~0x02);
                if (!writeAll(out, bytes))
                    return fail(QStringLiteral(
                        "Could not save the tags: %1")
                        .arg(out.errorString()));
            } else if (!copyRange(file, out, frame.offset,
                                  frame.offset + frame.size)) {
                return fail(QStringLiteral(
                    "Could not copy the tag while saving; the "
                    "original is unchanged."));
            }
        }
        if (!writeAll(out, QByteArray(int(paddedSize - bodySize),
                                      '\0')))
            return fail(QStringLiteral("Could not save the tags: %1")
                            .arg(out.errorString()));
        const qint64 audioEnd = v1.present ? file.size() - 128
                                           : file.size();
        if (!copyRange(file, out, parsed.audioStart, audioEnd))
            return fail(QStringLiteral(
                "Could not copy the audio while saving tags; the "
                "original is unchanged."));
        if (v1.present
                && !writeAll(out, updatedId3v1(v1.raw, fields)))
            return fail(QStringLiteral("Could not save the tags: %1")
                            .arg(out.errorString()));
        result.format = kind == Kind::NewId3
            ? QStringLiteral("ID3v2.4 (new tag)")
            : QStringLiteral("ID3v2.%1").arg(parsed.major);
    }

    file.close();
    if (!commitSave(out, target, error)) {
        result.error = error;
        return result;
    }
    // Success means the tags on disk are the tags asked for.
    const Info after = inspect(target);
    if (!after.supported || after.fields != fields) {
        result.error = QStringLiteral(
            "The tags were written but did not read back as "
            "saved, so check the file before relying on them.");
        return result;
    }
    result.ok = true;
    return result;
}

} // namespace TagEditor
