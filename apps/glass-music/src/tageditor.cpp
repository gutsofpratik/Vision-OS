#include "tageditor.h"
#include "tracktags.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>
#include <QVector>
#include <functional>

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

// ---- date / track values ---------------------------------------
// Canonical forms (tageditor.h): date "YYYY[-MM[-DD[THH:MM[:SS]
// [Z|+HH:MM]]]]", track "n[/total]" or "/total". A value that
// does not parse canonicalises to itself (cleaned), so a file's
// own free-text date/track survives a save that leaves it alone;
// validateFields() refuses only newly entered invalid values
// (write() exempts a value identical to the file's current one).
struct DateParts {
    bool valid = false;
    int year = 0, month = 0, day = 0; // month/day 0 = absent
    int hour = -1, minute = 0, second = -1; // hour -1 = no time
    QString zone; // "", "Z", "+HH:MM"
};
bool digitsOnly(const QString& text, int minLen, int maxLen) {
    if (text.size() < minLen || text.size() > maxLen) return false;
    for (QChar c : text) if (!c.isDigit()) return false;
    return true;
}
DateParts parseDate(const QString& raw) {
    DateParts out;
    QString text = cleanValue(raw);
    if (text.isEmpty()) return out;
    QString zone;
    if (text.endsWith(QLatin1Char('Z'))
            || text.endsWith(QLatin1Char('z'))) {
        zone = QStringLiteral("Z");
        text.chop(1);
    } else {
        // Trailing +HH:MM / -HHMM offset (only after a time).
        const int tAt = qMax(text.indexOf(QLatin1Char('T')),
                             text.indexOf(QLatin1Char(' ')));
        if (tAt > 0) {
            for (int i = text.size() - 1; i > tAt; --i) {
                if (text[i] == QLatin1Char('+')
                        || text[i] == QLatin1Char('-')) {
                    const QString off = text.mid(i + 1);
                    const QStringList hm = off.split(QLatin1Char(':'));
                    int oh = -1, om = -1;
                    if (hm.size() == 2 && digitsOnly(hm[0], 1, 2)
                            && digitsOnly(hm[1], 2, 2)) {
                        oh = hm[0].toInt(); om = hm[1].toInt();
                    } else if (digitsOnly(off, 4, 4)) {
                        oh = off.left(2).toInt();
                        om = off.mid(2).toInt();
                    }
                    if (oh < 0 || oh > 14 || om > 59) return out;
                    zone = QStringLiteral("%1%2:%3")
                        .arg(text[i])
                        .arg(oh, 2, 10, QLatin1Char('0'))
                        .arg(om, 2, 10, QLatin1Char('0'));
                    text = text.left(i);
                    break;
                }
            }
        }
    }
    QString datePart = text, timePart;
    const int tAt = qMax(text.indexOf(QLatin1Char('T')),
                         text.indexOf(QLatin1Char(' ')));
    if (tAt >= 0) {
        datePart = text.left(tAt);
        timePart = text.mid(tAt + 1);
        if (timePart.isEmpty()) return out;
    } else if (!zone.isEmpty()) {
        return out; // a zone without a time is not a date here
    }
    const QStringList d = datePart.split(QLatin1Char('-'));
    if (d.isEmpty() || d.size() > 3 || !digitsOnly(d[0], 4, 4))
        return out;
    out.year = d[0].toInt();
    if (out.year < 1) return out;
    if (d.size() >= 2) {
        if (!digitsOnly(d[1], 1, 2)) return out;
        out.month = d[1].toInt();
        if (out.month < 1 || out.month > 12) return out;
    }
    if (d.size() == 3) {
        if (!digitsOnly(d[2], 1, 2)) return out;
        out.day = d[2].toInt();
        static const int kDays[] = {31, 28, 31, 30, 31, 30,
                                    31, 31, 30, 31, 30, 31};
        int maxDay = kDays[out.month - 1];
        if (out.month == 2
                && ((out.year % 4 == 0 && out.year % 100 != 0)
                    || out.year % 400 == 0))
            maxDay = 29;
        if (out.day < 1 || out.day > maxDay) return out;
    }
    if (!timePart.isEmpty()) {
        if (d.size() != 3) return out; // time needs a full date
        const QStringList t = timePart.split(QLatin1Char(':'));
        if (t.size() < 2 || t.size() > 3
                || !digitsOnly(t[0], 1, 2)
                || !digitsOnly(t[1], 2, 2))
            return out;
        out.hour = t[0].toInt();
        out.minute = t[1].toInt();
        if (out.hour > 23 || out.minute > 59) return out;
        if (t.size() == 3) {
            if (!digitsOnly(t[2], 2, 2)) return out;
            out.second = t[2].toInt();
            if (out.second > 59) return out;
        }
    }
    out.zone = zone;
    out.valid = true;
    return out;
}
QString canonicalDate(const QString& raw) {
    const QString cleaned = cleanValue(raw);
    const DateParts d = parseDate(cleaned);
    if (!d.valid) return cleaned; // raw, preserved as-is
    QString out = QStringLiteral("%1")
        .arg(d.year, 4, 10, QLatin1Char('0'));
    if (d.month > 0)
        out += QStringLiteral("-%1")
            .arg(d.month, 2, 10, QLatin1Char('0'));
    if (d.day > 0)
        out += QStringLiteral("-%1")
            .arg(d.day, 2, 10, QLatin1Char('0'));
    if (d.hour >= 0) {
        out += QStringLiteral("T%1:%2")
            .arg(d.hour, 2, 10, QLatin1Char('0'))
            .arg(d.minute, 2, 10, QLatin1Char('0'));
        if (d.second >= 0)
            out += QStringLiteral(":%1")
                .arg(d.second, 2, 10, QLatin1Char('0'));
        out += d.zone;
    }
    return out;
}
struct TrackParts {
    bool valid = false;
    int number = 0; // 0 = absent (total-only)
    int total = 0;  // 0 = absent
};
TrackParts parseTrack(const QString& raw) {
    TrackParts out;
    const QString text = cleanValue(raw);
    if (text.isEmpty()) return out;
    const QStringList parts = text.split(QLatin1Char('/'));
    if (parts.size() > 2) return out;
    auto number = [](const QString& part, int& value) {
        const QString p = part.trimmed();
        if (p.isEmpty()) { value = 0; return true; }
        if (!digitsOnly(p, 1, 5)) return false;
        value = p.toInt();
        return value <= 65535;
    };
    if (!number(parts[0], out.number)) return out;
    if (parts.size() == 2 && !number(parts[1], out.total))
        return out;
    if (out.number == 0 && out.total == 0) return out;
    if (out.total > 0 && out.number > out.total) return out;
    out.valid = true;
    return out;
}
QString canonicalTrack(const QString& raw) {
    const QString cleaned = cleanValue(raw);
    const TrackParts t = parseTrack(cleaned);
    if (!t.valid) {
        // "0" / "0/0" mean no track, not a raw value to keep.
        const QString squashed = QString(cleaned)
            .remove(QLatin1Char(' '));
        if (squashed == QStringLiteral("0")
                || squashed == QStringLiteral("0/0"))
            return QString();
        return cleaned;
    }
    QString out = t.number > 0 ? QString::number(t.number)
                               : QString();
    if (t.total > 0)
        out += QLatin1Char('/') + QString::number(t.total);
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
qint64 le64(const QByteArray& b, int at) {
    quint64 v = 0;
    for (int i = 7; i >= 0; --i)
        v = (v << 8) | quint8(b[at + i]);
    return qint64(v);
}
void appendLe64(QByteArray& b, qint64 v) {
    const quint64 u = quint64(v);
    for (int i = 0; i < 8; ++i) b += char(u >> (8 * i));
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

// `existing` is the file's current fields: a date/track that
// does not parse but is already in the file and unchanged is
// kept verbatim, never a reason to refuse an unrelated edit.
QString validateFields(const TagEditor::Fields& f,
                       const TagEditor::Fields& existing = {}) {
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
    if (error.isEmpty() && !f.date.isEmpty()
            && f.date != existing.date
            && !parseDate(f.date).valid)
        error = QStringLiteral(
            "\u201c%1\u201d is not a date Music can write. Use "
            "YYYY, YYYY-MM or YYYY-MM-DD (a time may follow, "
            "like 2020-05-01T10:30), or clear the field.")
            .arg(f.date);
    if (error.isEmpty() && !f.track.isEmpty()
            && f.track != existing.track
            && !parseTrack(f.track).valid)
        error = QStringLiteral(
            "\u201c%1\u201d is not a track number Music can "
            "write. Use a number like 3, or 3/12 for track 3 "
            "of 12 (the number cannot pass the total), or "
            "clear the field.").arg(f.track);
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
    const QString year = cleanValue(
        QString::fromLatin1(trailer.mid(93, 4)));
    if (digitsOnly(year, 4, 4) && year != QStringLiteral("0000"))
        out.fields.date = year;
    // ID3v1.1 track: comment byte 28 is NUL, byte 29 the track.
    if (trailer[125] == '\0' && quint8(trailer[126]) != 0)
        out.fields.track = QString::number(quint8(trailer[126]));
    const int genreId = quint8(trailer[127]);
    if (genreId != 255) {
        const QString genre = TrackTags::genreNameForId(genreId);
        if (!genre.isEmpty()) out.fields.genres = {genre};
    }
    return out;
}

// Trailer updated to match the edited fields (comment bytes
// preserved, except the ID3v1.1 track byte when setting it
// cannot truncate a comment): a cleared field must stay
// cleared, not be refilled from the trailer on the next scan.
// A raw unparseable date leaves the year bytes alone (the v2
// value is the one shown; the trailer is not ours to guess).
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
    const DateParts date = parseDate(f.date);
    if (date.valid) {
        const QByteArray year = QStringLiteral("%1")
            .arg(date.year, 4, 10, QLatin1Char('0')).toLatin1();
        for (int i = 0; i < 4; ++i) out[93 + i] = year[i];
    } else if (f.date.isEmpty()) {
        for (int i = 0; i < 4; ++i) out[93 + i] = '\0';
    }
    const TrackParts track = parseTrack(f.track);
    if (track.valid && track.number >= 1 && track.number <= 255) {
        // Only where byte 28 is already NUL/blank: forcing the
        // v1.1 layout would truncate a real comment.
        if (out[125] == '\0' || out[125] == ' ') {
            out[125] = '\0';
            out[126] = char(track.number);
        }
    } else if ((f.track.isEmpty() || track.valid)
               && out[125] == '\0') {
        out[126] = '\0'; // cleared / too large for one byte;
                          // only in v1.1 layout, never eating
                          // a comment's last byte
    }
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
    if (fields.date.isEmpty()) fields.date = v1.fields.date;
    if (fields.track.isEmpty()) fields.track = v1.fields.track;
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
    // 4 genre, 5 composer, 6 date, 7 track. Date's v2.2/v2.3
    // entry is the year frame; TDAT/TDA + TIME/TIM ride along
    // in editedId3Frames()/parseId3().
    static const char* const v2[] = {"TT2", "TP1", "TP2", "TAL",
                                     "TCO", "TCM", "TYE", "TRK"};
    static const char* const v34[] = {"TIT2", "TPE1", "TPE2",
                                      "TALB", "TCON", "TCOM",
                                      "TDRC", "TRCK"};
    return QString::fromLatin1(major == 2 ? v2[fieldIndex]
                                          : v34[fieldIndex]);
}
// Every frame id the editor owns, in any version: a v2.4 tag
// carrying a stray TYER (some taggers write both) has it synced
// into TDRC rather than left to contradict the sheet, and a
// v2.3 tag carrying TDRC likewise. TDOR/TORY (original
// release) are NOT owned and stay preserved.
int editedFieldIndex(const QString& id) {
    for (int major : {2, 3})
        for (int i = 0; i < 8; ++i)
            if (id == editedFrameId(major, i)) return i;
    if (id == QStringLiteral("TYER")
            || id == QStringLiteral("TDAT")
            || id == QStringLiteral("TIME")
            || id == QStringLiteral("TDA")
            || id == QStringLiteral("TIM"))
        return 6;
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
    case 6: // date: first value wins, like title/album
        if (fields.date.isEmpty()) fields.date = value;
        break;
    case 7: { // track: first wins; a total already seen (a
              // TRACKTOTAL entry before TRACKNUMBER) merges in
        if (fields.track.isEmpty()) {
            fields.track = value;
        } else {
            const TrackParts have = parseTrack(fields.track);
            const TrackParts got = parseTrack(value);
            if (have.valid && have.number == 0 && got.valid
                    && got.number > 0)
                fields.track = QStringLiteral("%1/%2")
                    .arg(got.number)
                    .arg(got.total > 0 ? got.total : have.total);
        }
        break;
    }
    case 8: { // TRACKTOTAL / TOTALTRACKS (Vorbis comments)
        const TrackParts total = parseTrack(value);
        if (!total.valid || total.number == 0) break;
        const TrackParts have = parseTrack(fields.track);
        if (fields.track.isEmpty()) {
            fields.track = QStringLiteral("/%1").arg(total.number);
        } else if (have.valid && have.total == 0) {
            fields.track = have.number > 0
                ? QStringLiteral("%1/%2").arg(have.number)
                      .arg(total.number)
                : QStringLiteral("/%1").arg(total.number);
        }
        break;
    }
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
    // Date frames collect separately: TDRC is a whole timestamp,
    // TYER/TYE + TDAT/TDA (DDMM) + TIME/TIM (HHMM) are parts of
    // one date, assembled after the loop.
    QString dateFull, dateYear, dateDayMonth, dateTime;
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
                    if (fieldIndex == 6) {
                        const QString value = cleanValue(
                            text.split(QChar('\0')).first());
                        QString* slot = &dateFull;
                        if (id == QStringLiteral("TYER")
                                || id == QStringLiteral("TYE"))
                            slot = &dateYear;
                        else if (id == QStringLiteral("TDAT")
                                 || id == QStringLiteral("TDA"))
                            slot = &dateDayMonth;
                        else if (id == QStringLiteral("TIME")
                                 || id == QStringLiteral("TIM"))
                            slot = &dateTime;
                        if (slot->isEmpty()) *slot = value;
                    } else {
                        for (const QString& value
                             : text.split(QChar('\0')))
                            addDecodedValue(out.fields, fieldIndex,
                                            value);
                    }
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
    // Assemble the date: a full TDRC wins; otherwise the year
    // frame, refined by DDMM / HHMM parts when they parse. A
    // year frame that does not parse is shown verbatim (and
    // kept verbatim by a save that leaves it alone).
    if (!dateFull.isEmpty()) {
        out.fields.date = dateFull;
    } else if (!dateYear.isEmpty()) {
        out.fields.date = dateYear;
        if (digitsOnly(dateYear, 4, 4)
                && digitsOnly(dateDayMonth, 4, 4)) {
            const int day = dateDayMonth.left(2).toInt();
            const int month = dateDayMonth.mid(2).toInt();
            const QString candidate = QStringLiteral("%1-%2-%3")
                .arg(dateYear)
                .arg(month, 2, 10, QLatin1Char('0'))
                .arg(day, 2, 10, QLatin1Char('0'));
            if (parseDate(candidate).valid) {
                out.fields.date = candidate;
                if (digitsOnly(dateTime, 4, 4)) {
                    const int hour = dateTime.left(2).toInt();
                    const int minute = dateTime.mid(2).toInt();
                    if (hour <= 23 && minute <= 59)
                        out.fields.date += QStringLiteral(
                            "T%1:%2")
                            .arg(hour, 2, 10, QLatin1Char('0'))
                            .arg(minute, 2, 10, QLatin1Char('0'));
                }
            }
        }
    }
    out.ok = true;
    return out;
}

QByteArray encodeId3Frame(int major, const QString& frameId,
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
    QByteArray frame = frameId.toLatin1();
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
    auto frame = [&out, major](int fieldIndex,
                               const QStringList& values) {
        out += encodeId3Frame(major, editedFrameId(major, fieldIndex),
                              values);
    };
    frame(0, f.title.isEmpty() ? QStringList{}
                               : QStringList{f.title});
    frame(1, f.artists);
    frame(2, f.albumArtists);
    frame(3, f.album.isEmpty() ? QStringList{}
                               : QStringList{f.album});
    frame(4, f.genres);
    frame(5, f.composers);
    // Date: v2.4 one TDRC timestamp; v2.2/v2.3 the year frame
    // plus DDMM / HHMM parts. A raw unparseable date rides in
    // the year/TDRC frame verbatim (write() only lets it through
    // when it is the file's own unchanged value). Seconds or a
    // timezone on v2.2/v2.3 refuse in write() before this runs.
    if (!f.date.isEmpty()) {
        const DateParts date = parseDate(f.date);
        if (major == 4) {
            frame(6, {f.date});
        } else if (!date.valid) {
            out += encodeId3Frame(
                major,
                major == 2 ? QStringLiteral("TYE")
                           : QStringLiteral("TYER"),
                {f.date});
        } else {
            out += encodeId3Frame(
                major,
                major == 2 ? QStringLiteral("TYE")
                           : QStringLiteral("TYER"),
                {QStringLiteral("%1").arg(date.year, 4, 10,
                                           QLatin1Char('0'))});
            if (date.day > 0)
                out += encodeId3Frame(
                    major,
                    major == 2 ? QStringLiteral("TDA")
                               : QStringLiteral("TDAT"),
                    {QStringLiteral("%1%2")
                         .arg(date.day, 2, 10, QLatin1Char('0'))
                         .arg(date.month, 2, 10,
                              QLatin1Char('0'))});
            if (date.hour >= 0)
                out += encodeId3Frame(
                    major,
                    major == 2 ? QStringLiteral("TIM")
                               : QStringLiteral("TIME"),
                    {QStringLiteral("%1%2")
                         .arg(date.hour, 2, 10, QLatin1Char('0'))
                         .arg(date.minute, 2, 10,
                              QLatin1Char('0'))});
        }
    }
    frame(7, f.track.isEmpty() ? QStringList{}
                               : QStringList{f.track});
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
    if (keyUpper == QStringLiteral("DATE")) return 6;
    if (keyUpper == QStringLiteral("TRACKNUMBER")) return 7;
    if (keyUpper == QStringLiteral("TRACKTOTAL")
            || keyUpper == QStringLiteral("TOTALTRACKS"))
        return 8; // folded into the track total, never rewritten
    return -1;
}

// A Vorbis-comment body (vendor + counted KEY=value entries),
// shared by the native FLAC block and the Ogg Vorbis/Opus
// comment packet. Edited keys are decoded into fields; every
// other entry survives byte-for-byte, even keyless ones.
// `allowTrailing` is the OpusTags case: bytes after the last
// entry are padding some taggers leave, preserved as-is.
struct CommentBody {
    QByteArray vendor;
    QVector<QByteArray> preservedEntries;
    TagEditor::Fields fields;
    QByteArray trailing;
};
bool parseCommentBody(const QByteArray& body, bool allowTrailing,
                      const QString& label, CommentBody& out,
                      QString& error) {
    auto refuse = [&error, &label](const char* what) {
        error = QStringLiteral("The %1 %2, so it will not be "
                               "rewritten.")
                    .arg(label, QString::fromLatin1(what));
        return false;
    };
    if (body.size() < 8) return refuse("is truncated");
    int pos = 0;
    const quint32 vendorLen = le32(body, pos); pos += 4;
    if (pos + qint64(vendorLen) + 4 > body.size())
        return refuse("is corrupt");
    out.vendor = body.mid(pos, int(vendorLen));
    pos += int(vendorLen);
    const quint32 count = le32(body, pos); pos += 4;
    for (quint32 i = 0; i < count; ++i) {
        if (pos + 4 > body.size()) return refuse("is corrupt");
        const quint32 entryLen = le32(body, pos); pos += 4;
        if (pos + qint64(entryLen) > body.size())
            return refuse("is corrupt");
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
            out.preservedEntries.append(entry);
        }
    }
    if (pos != body.size()) {
        if (!allowTrailing)
            return refuse("has trailing bytes this editor "
                          "cannot account for");
        out.trailing = body.mid(pos);
    }
    return true;
}

QByteArray buildCommentBody(const QByteArray& vendor,
                            const QVector<QByteArray>& preserved,
                            const TagEditor::Fields& f) {
    QVector<QByteArray> entries = preserved;
    auto add = [&entries](const char* key,
                          const QStringList& values) {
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
    add("DATE", f.date.isEmpty() ? QStringList{}
                                 : QStringList{f.date});
    add("TRACKNUMBER", f.track.isEmpty() ? QStringList{}
                                         : QStringList{f.track});
    QByteArray body;
    appendLe32(body, quint32(vendor.size()));
    body += vendor;
    appendLe32(body, quint32(entries.size()));
    for (const QByteArray& entry : entries) {
        appendLe32(body, quint32(entry.size()));
        body += entry;
    }
    return body;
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
        if (body.size() != block.length) {
            out.error = QStringLiteral(
                "The FLAC comment block is truncated, so it will "
                "not be rewritten.");
            return out;
        }
        CommentBody comment;
        if (!parseCommentBody(body, false,
                              QStringLiteral("FLAC comment block"),
                              comment, out.error))
            return out;
        out.vendor = comment.vendor;
        out.preservedEntries = comment.preservedEntries;
        out.fields = comment.fields;
    }
    out.ok = true;
    return out;
}

// ---- Ogg (Vorbis / Opus) ---------------------------------------
// The comment packet is packet 2 (\x03vorbis / OpusTags) and
// carries the same Vorbis-comment body as a FLAC block. Only
// the pages the comment packet touches are rebuilt: pages
// before them are copied byte-for-byte, the segments sharing
// the comment's first/last page with the neighbouring packets
// (a real Vorbis file packs comment + setup header on one
// page) keep their exact segment sizes and bytes, and pages
// after them are copied byte-for-byte too unless the comment
// grew or shrank across a page boundary, in which case only
// their sequence number and page CRC change. Audio/setup
// packets and every page granule position are preserved;
// rebuilt comment pages carry granule 0. A missing comment
// packet is inserted before the setup/audio packet, like the
// FLAC block insertion. The whole stream is validated first
// (page structure, CRCs, one serial, consecutive sequences,
// continued-packet flags, EOS, no incomplete final packet):
// chained/multiplexed streams, FLAC-in-Ogg, Speex and other
// codecs, corrupt pages and truncated files refuse with the
// reason instead of being rewritten on a guess.
struct OggPage {
    qint64 offset = 0;     // page header offset
    qint64 size = 0;       // whole page, header + table + data
    quint8 flags = 0;      // 1 continued, 2 BOS, 4 EOS
    qint64 granule = 0;
    quint32 sequence = 0;
    QVector<quint8> segments;
    qint64 dataOffset = 0;
    qint64 dataSize = 0;
};
struct OggPacketRef {
    int startPage = -1;
    int startSegment = 0;
    int endPage = -1;
    int endSegment = 0;    // inclusive
    qint64 size = 0;
    QByteArray head;       // first bytes (codec/magic checks)
    QByteArray bytes;      // packet 2 only, up to the tag cap
    bool tooLarge = false;
};
struct ParsedOgg {
    bool ok = false;
    QString error;
    bool opus = false;
    QString format;
    quint32 serial = 0;
    QVector<OggPage> pages;
    // Rebuilt region: pages [regionStartPage, regionEndPage].
    // Segments before prefixSegments in the first of them
    // belong to packet 1; segments from tailStartSegment in
    // the last belong to the following packet(s). For an
    // inserted comment both pages are the page packet 2
    // starts on and the tail is packet 2 itself.
    int regionStartPage = -1;
    int regionEndPage = -1;
    int prefixSegments = 0;
    int tailStartSegment = 0;
    CommentBody comment;   // vendor/preserved/fields/trailing
};

// Ogg page CRC: CRC-32, polynomial 0x04c11db7, initial value
// 0, no reflection, no final XOR, over the whole page with
// the CRC field itself zeroed.
quint32 oggCrc(const QByteArray& page) {
    static const QVector<quint32> table = [] {
        QVector<quint32> t(256);
        for (quint32 i = 0; i < 256; ++i) {
            quint32 r = i << 24;
            for (int bit = 0; bit < 8; ++bit)
                r = (r & 0x80000000u)
                    ? (r << 1) ^ 0x04c11db7u : (r << 1);
            t[int(i)] = r;
        }
        return t;
    }();
    quint32 crc = 0;
    for (int i = 0; i < page.size(); ++i) {
        const quint8 byte = (i >= 22 && i < 26)
            ? quint8(0) : quint8(page[i]);
        crc = (crc << 8) ^ table[int(((crc >> 24) ^ byte) & 0xFF)];
    }
    return crc;
}

QByteArray buildOggPage(quint8 flags, qint64 granule,
                        quint32 serial, quint32 sequence,
                        const QVector<quint8>& segments,
                        const QByteArray& data) {
    QByteArray page = QByteArrayLiteral("OggS");
    page += char(0); // stream structure version
    page += char(flags);
    appendLe64(page, granule);
    appendLe32(page, serial);
    appendLe32(page, sequence);
    appendLe32(page, 0); // CRC, filled in below
    page += char(segments.size());
    for (quint8 segment : segments) page += char(segment);
    page += data;
    const quint32 crc = oggCrc(page);
    for (int i = 0; i < 4; ++i)
        page[22 + i] = char(crc >> (8 * i));
    return page;
}

ParsedOgg parseOgg(QFile& file) {
    ParsedOgg out;
    auto corrupt = [&out](const QString& message) {
        out.error = message;
        return out;
    };
    const QString chained = QStringLiteral(
        "That Ogg file contains more than one stream (chained "
        "or multiplexed), so it will not be rewritten.");
    const QString truncated = QStringLiteral(
        "That Ogg file is truncated, so it will not be "
        "rewritten.");
    auto corruptPage = [&corrupt]() {
        return corrupt(QStringLiteral(
            "That Ogg file has a corrupt page, so it will not "
            "be rewritten."));
    };

    QVector<OggPacketRef> packets; // first few, for the headers
    qint64 packetCount = 0;
    bool inPacket = false; // previous page ended mid-packet
    OggPacketRef current;
    bool eosSeen = false;
    qint64 at = 0;
    while (at < file.size()) {
        if (eosSeen) return corrupt(chained);
        if (file.size() - at < 27) return corrupt(truncated);
        if (!file.seek(at)) return corrupt(truncated);
        const QByteArray head = file.read(27);
        if (head.size() < 27) return corrupt(truncated);
        if (!head.startsWith("OggS")) return corruptPage();
        if (quint8(head[4]) != 0) return corruptPage();
        OggPage page;
        page.offset = at;
        page.flags = quint8(head[5]);
        if (page.flags & ~quint8(0x07)) return corruptPage();
        page.granule = le64(head, 6);
        const quint32 serial = le32(head, 14);
        page.sequence = le32(head, 18);
        const int segmentCount = quint8(head[26]);
        const QByteArray table = file.read(segmentCount);
        if (table.size() < segmentCount)
            return corrupt(truncated);
        for (char c : table) {
            page.segments.append(quint8(c));
            page.dataSize += quint8(c);
        }
        page.dataOffset = at + 27 + segmentCount;
        page.size = 27 + segmentCount + page.dataSize;
        if (at + page.size > file.size())
            return corrupt(truncated);
        const int index = int(out.pages.size());
        if (index == 0) {
            out.serial = serial;
            if (!(page.flags & 0x02)) return corruptPage(); // BOS
        } else {
            if (serial != out.serial) return corrupt(chained);
            if (page.flags & 0x02) return corrupt(chained);
            if (page.sequence
                    != out.pages.first().sequence + quint32(index))
                return corrupt(QStringLiteral(
                    "That Ogg file is missing a page (its page "
                    "sequence breaks), so it will not be "
                    "rewritten."));
        }
        if (bool(page.flags & 0x01) != inPacket)
            return corruptPage();
        if (page.flags & 0x04) eosSeen = true;
        // CRC over the whole page; the data is needed anyway
        // while the header packets are being reassembled.
        if (!file.seek(at)) return corrupt(truncated);
        const QByteArray raw = file.read(page.size);
        if (raw.size() != page.size) return corrupt(truncated);
        if (oggCrc(raw) != le32(raw, 22))
            return corrupt(QStringLiteral(
                "An Ogg page fails its checksum (CRC), so the "
                "file is corrupt and will not be rewritten."));
        qint64 pos = page.dataOffset;
        for (int i = 0; i < page.segments.size(); ++i) {
            const int len = page.segments[i];
            if (!inPacket) {
                current = OggPacketRef();
                current.startPage = index;
                current.startSegment = i;
                inPacket = true;
            }
            const int dataAt = int(27 + segmentCount
                                   + (pos - page.dataOffset));
            if (current.head.size() < 16)
                current.head += raw.mid(
                    dataAt, qMin(len, 16 - int(current.head.size())));
            if (packetCount == 1 && !current.tooLarge) {
                if (current.size + len > kMaxTagBytes) {
                    current.tooLarge = true;
                    current.bytes.clear();
                } else {
                    current.bytes += raw.mid(dataAt, len);
                }
            }
            current.size += len;
            pos += len;
            if (len < 255) { // packet complete
                current.endPage = index;
                current.endSegment = i;
                if (packets.size() < 4) packets.append(current);
                ++packetCount;
                inPacket = false;
            }
        }
        out.pages.append(page);
        at += page.size;
    }
    if (out.pages.isEmpty() || !eosSeen || inPacket
            || packetCount == 0)
        return corrupt(truncated);

    const OggPacketRef& id = packets.first();
    const QByteArray vorbisId("\x01vorbis", 7);
    const QByteArray vorbisComment("\x03vorbis", 7);
    const QByteArray vorbisSetup("\x05vorbis", 7);
    if (id.head.startsWith(QByteArray("\x7f""FLAC", 5)))
        return corrupt(QStringLiteral(
            "FLAC-in-Ogg tags are read-only in Music for now, "
            "so this file cannot be retagged here."));
    if (id.head.startsWith("Speex   "))
        return corrupt(QStringLiteral(
            "Speex tags are read-only in Music for now, so "
            "this file cannot be retagged here."));
    if (id.head.startsWith(vorbisId)) {
        out.opus = false;
        if (id.size != 30)
            return corrupt(QStringLiteral(
                "That Ogg Vorbis identification header is "
                "corrupt, so the file will not be rewritten."));
    } else if (id.head.startsWith("OpusHead")) {
        out.opus = true;
        if (id.size < 19)
            return corrupt(QStringLiteral(
                "That Ogg Opus identification header is "
                "corrupt, so the file will not be rewritten."));
    } else {
        return corrupt(QStringLiteral(
            "That Ogg file's codec is not Vorbis or Opus, so "
            "its tags are read-only in Music for now."));
    }
    out.format = out.opus
        ? QStringLiteral("Ogg Opus comment")
        : QStringLiteral("Ogg Vorbis comment");
    if (packetCount < 2) return corrupt(truncated);

    const QByteArray magic = out.opus
        ? QByteArrayLiteral("OpusTags") : vorbisComment;
    const OggPacketRef& second = packets[1];
    if (second.head.startsWith(magic)) {
        if (second.tooLarge)
            return corrupt(QStringLiteral(
                "That Ogg comment packet is too large to "
                "rewrite safely."));
        QByteArray body = second.bytes.mid(magic.size());
        if (!out.opus) {
            // Vorbis comment ends with a framing byte (bit 0
            // set, the rest reserved zero).
            if (body.isEmpty() || quint8(body.back()) != 0x01)
                return corrupt(QStringLiteral(
                    "That Ogg Vorbis comment packet is corrupt, "
                    "so the file will not be rewritten."));
            body.chop(1);
        }
        if (!parseCommentBody(body, out.opus,
                              QStringLiteral("Ogg comment packet"),
                              out.comment, out.error))
            return out;
        if (!out.opus
                && (packetCount < 3
                    || !packets[2].head.startsWith(vorbisSetup)))
            return corrupt(QStringLiteral(
                "That Ogg Vorbis file has no setup header "
                "after its comment packet, so it will not be "
                "rewritten."));
        out.regionStartPage = second.startPage;
        out.regionEndPage = second.endPage;
        out.prefixSegments = second.startSegment;
        out.tailStartSegment = second.endSegment + 1;
    } else {
        // No comment packet: insert one before packet 2 (the
        // Vorbis setup header, or the first Opus audio packet),
        // the same offer a comment-less FLAC file gets.
        if (!out.opus) {
            if (!second.head.startsWith(vorbisSetup))
                return corrupt(QStringLiteral(
                    "That Ogg Vorbis file has neither a comment "
                    "packet nor a setup header where one was "
                    "expected, so it will not be rewritten."));
            if (packetCount >= 3
                    && packets[2].head.startsWith(vorbisComment))
                return corrupt(QStringLiteral(
                    "That Ogg Vorbis comment packet is in the "
                    "wrong place, so the file will not be "
                    "rewritten."));
        }
        out.regionStartPage = second.startPage;
        out.regionEndPage = second.startPage;
        out.prefixSegments = second.startSegment;
        out.tailStartSegment = second.startSegment;
    }
    out.ok = true;
    return out;
}

// Segment data of one original page, for the prefix/tail
// segments that share a page with the comment packet.
QByteArray oggPageData(QFile& file, const OggPage& page) {
    if (!file.seek(page.dataOffset)) return {};
    return file.read(page.dataSize);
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
        bool seenItrk = false;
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
            else if (code == "ICRD"
                     && out.infoFields.date.isEmpty())
                out.infoFields.date = value;
            else if (code == "ITRK" && !seenItrk) {
                seenItrk = true;
                out.infoFields.track = value;
            }
            else if (code == "IPRT"
                     && out.infoFields.track.isEmpty())
                // ffmpeg writes the track as IPRT ("part");
                // ITRK wins when both are present.
                out.infoFields.track = value;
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
// LIST INFO body with INAM/IART/IPRD/ICRD/ITRK synced to the
// fields (other INFO entries preserved byte-for-byte). ICRD
// carries the date part only -- INFO has no time grammar --
// the id3 chunk keeps any time; ITRK carries "n/total".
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
        if (code != "INAM" && code != "IART" && code != "IPRD"
                && code != "ICRD" && code != "ITRK"
                && code != "IPRT") // IPRT syncs into ITRK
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
    const DateParts date = parseDate(fields.date);
    addInfo("ICRD", date.valid ? fields.date.left(10)
                                : fields.date);
    addInfo("ITRK", fields.track);
    return out;
}

// ---- MP4/M4A (iTunes atoms) ------------------------------------
// Tags live in moov/udta/meta/ilst (meta directly under moov in
// some files): each item (©nam/©ART/aART/©alb/©gen/©wrt/©day,
// the binary trkn, plus the gnre genre index) carries "data"
// children (type flags + locale + value). Editing rebuilds
// only the ilst items it owns
// -- every other item (covr, ©lyr, disk, ---- custom, ...),
// every other meta/udta/moov child and every other top-level
// box (ftyp, free, mdat, ...) is copied byte-for-byte, and a
// missing udta/meta/ilst chain is created (meta with an mdir
// hdlr, like iTunes/ffmpeg write). gnre is always dropped: its
// genre is shown in the sheet and written back as ©gen, so a
// cleared genre cannot refill from the index (the ID3v1/WAV
// INFO sync rule). Multi-values are one data atom per value,
// which is what the reader accumulates.
//
// The one real hazard is absolute chunk offsets: stco/co64
// entries point into mdat, so when moov sits before mdat and
// changes size every later offset shifts. Entries before moov
// are untouched, entries at/after the old moov end shift by
// exactly the moov size delta (overflow refuses), and an entry
// pointing inside moov or past EOF refuses -- the file is
// already corrupt and guessing would corrupt it further.
// Fragmented files (moof/mvex/sidx/mfra: their offsets are
// relative to fragment bases this editor does not model),
// encrypted/DRM files (pssh, sinf/schm, enca/encv sample
// entries), media in another file (a dref entry that is not
// self-contained), more than one moov/ilst, and boxes that do
// not tile their parent exactly all refuse with the reason.
// moov is rebuilt in memory (capped); mdat is only ever
// stream-copied, never read.
struct Mp4Box {
    QByteArray type;
    qint64 offset = 0;     // header offset (file or moov-relative)
    qint64 size = 0;       // whole box, header included
    qint64 headerSize = 8;
    qint64 bodyAt() const { return offset + headerSize; }
    qint64 bodySize() const { return size - headerSize; }
    qint64 end() const { return offset + size; }
};

// Boxes tiling [start, end) exactly, or an error. `readHead`
// fetches bytes at an absolute offset (file or memory).
template <typename ReadHead>
bool parseMp4Boxes(qint64 start, qint64 end, ReadHead readHead,
                   QVector<Mp4Box>& boxes, QString& error) {
    qint64 at = start;
    while (at < end) {
        if (end - at < 8) {
            error = QStringLiteral(
                "That MP4 file has trailing bytes that are not "
                "a box, so it will not be rewritten.");
            return false;
        }
        const QByteArray head = readHead(at, 16);
        if (head.size() < 8) {
            error = QStringLiteral(
                "That MP4 file is truncated, so it will not be "
                "rewritten.");
            return false;
        }
        Mp4Box box;
        box.type = head.mid(4, 4);
        box.offset = at;
        const quint32 size32 = be32(head, 0);
        if (size32 == 1) { // 64-bit largesize
            if (head.size() < 16) {
                error = QStringLiteral(
                    "That MP4 file is truncated, so it will "
                    "not be rewritten.");
                return false;
            }
            box.headerSize = 16;
            box.size = (qint64(be32(head, 8)) << 32)
                     | qint64(be32(head, 12));
        } else if (size32 == 0) {
            box.size = end - at; // extends to the parent's end
        } else {
            box.size = size32;
        }
        if (box.size < box.headerSize || at + box.size > end) {
            error = QStringLiteral(
                "An MP4 box claims more bytes than its parent "
                "has, so the file will not be rewritten.");
            return false;
        }
        boxes.append(box);
        if (boxes.size() > 4096) {
            error = QStringLiteral(
                "That MP4 file has too many boxes to rewrite "
                "safely.");
            return false;
        }
        at += box.size;
    }
    return true;
}

QByteArray mp4Box(const QByteArray& type, const QByteArray& body) {
    QByteArray out;
    appendBe32(out, quint32(body.size() + 8));
    out += type;
    out += body;
    return out;
}

QByteArray mp4EditedType(int fieldIndex) {
    // fieldIndex: 0 title, 1 artist, 2 album artist, 3 album,
    // 4 genre, 5 composer, 6 date, 7 track (same order as the
    // ID3/Vorbis maps; track's data atom is binary, not text).
    static const QByteArray types[] = {
        QByteArray("\xA9nam", 4), QByteArray("\xA9" "ART", 4),
        QByteArrayLiteral("aART"), QByteArray("\xA9" "alb", 4),
        QByteArray("\xA9gen", 4), QByteArray("\xA9wrt", 4),
        QByteArray("\xA9" "day", 4), QByteArrayLiteral("trkn")};
    return types[fieldIndex];
}
int mp4EditedFieldIndex(const QByteArray& type) {
    for (int i = 0; i < 8; ++i)
        if (type == mp4EditedType(i)) return i;
    return -1;
}

QString decodeMp4Text(const QByteArray& bytes, quint32 dataType) {
    // Reader rules (src/tracktags.cpp): type 2 is UTF-16BE,
    // anything else is BOM-sniffed UTF-16 / UTF-8 with a
    // Latin-1 fallback for invalid UTF-8.
    if (dataType == 2) return decodeUtf16(bytes, true);
    if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFF
            && quint8(bytes[1]) == 0xFE)
        return decodeUtf16(bytes.mid(2), false);
    if (bytes.size() >= 2 && quint8(bytes[0]) == 0xFE
            && quint8(bytes[1]) == 0xFF)
        return decodeUtf16(bytes.mid(2), true);
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder.decode(bytes);
    if (decoder.hasError()) return QString::fromLatin1(bytes);
    return text;
}

struct ParsedMp4 {
    bool ok = false;
    QString error;
    QString format;
    TagEditor::Fields fields;
    QVector<Mp4Box> top;       // file offsets
    int moovIndex = -1;
    QByteArray moov;           // whole moov box, header included
    QVector<Mp4Box> moovChildren; // moov-relative offsets
    int udtaChild = -1;        // index into moovChildren, or -1
    int metaChild = -1;        // meta under moov (no udta), or -1
    QVector<Mp4Box> udtaChildren;
    int metaInUdta = -1;       // index into udtaChildren, or -1
    QVector<Mp4Box> metaChildren;
    int ilstInMeta = -1;       // index into metaChildren, or -1
    QByteArray metaVersionFlags; // 4 bytes, preserved
    QVector<Mp4Box> ilstItems; // moov-relative
};

// Walk the moov subtree (in memory) collecting what the writer
// must account for: the single ilst, chunk-offset boxes, and
// the refusal shapes. Container children must tile exactly.
struct Mp4Walk {
    int ilstCount = 0;
    qint64 ilstAt = -1; // moov-relative offset of the ilst box
    QString error;
};
bool walkMp4Moov(const QByteArray& moov, qint64 start, qint64 end,
                 int depth, Mp4Walk& walk) {
    QVector<Mp4Box> boxes;
    auto readHead = [&moov](qint64 at, qint64 count) {
        return moov.mid(int(at), int(count));
    };
    if (!parseMp4Boxes(start, end, readHead, boxes, walk.error))
        return false;
    static const QByteArray containers[] = {
        QByteArrayLiteral("moov"), QByteArrayLiteral("trak"),
        QByteArrayLiteral("mdia"), QByteArrayLiteral("minf"),
        QByteArrayLiteral("stbl"), QByteArrayLiteral("edts"),
        QByteArrayLiteral("dinf"), QByteArrayLiteral("udta")};
    for (const Mp4Box& box : boxes) {
        const QByteArray& type = box.type;
        if (type == "moof" || type == "mvex" || type == "sidx"
                || type == "mfra") {
            walk.error = QStringLiteral(
                "That MP4 file is fragmented (streaming "
                "layout), so its tags are read-only in Music "
                "for now.");
            return false;
        }
        if (type == "pssh" || type == "sinf" || type == "schm") {
            walk.error = QStringLiteral(
                "That MP4 file is encrypted (DRM), so it "
                "cannot be retagged here.");
            return false;
        }
        if (type == "ilst") {
            ++walk.ilstCount;
            walk.ilstAt = box.offset;
            continue; // items are parsed separately
        }
        if (type == "meta") {
            if (box.bodySize() < 4) {
                walk.error = QStringLiteral(
                    "That MP4 file's metadata box is corrupt, "
                    "so it will not be rewritten.");
                return false;
            }
            if (depth < 8 && !walkMp4Moov(moov, box.bodyAt() + 4,
                                          box.end(), depth + 1,
                                          walk))
                return false;
            continue;
        }
        if (type == "stsd") {
            // version/flags + entry count + sample entries;
            // an encrypted entry type refuses the file.
            if (box.bodySize() < 8) {
                walk.error = QStringLiteral(
                    "That MP4 file's sample table is corrupt, "
                    "so it will not be rewritten.");
                return false;
            }
            const quint32 count = be32(moov, int(box.bodyAt()) + 4);
            qint64 at = box.bodyAt() + 8;
            for (quint32 i = 0; i < count; ++i) {
                if (at + 8 > box.end()) {
                    walk.error = QStringLiteral(
                        "That MP4 file's sample table is "
                        "corrupt, so it will not be rewritten.");
                    return false;
                }
                const QByteArray entryType = moov.mid(int(at) + 4, 4);
                if (entryType == "enca" || entryType == "encv"
                        || entryType == "encs") {
                    walk.error = QStringLiteral(
                        "That MP4 file is encrypted (DRM), so "
                        "it cannot be retagged here.");
                    return false;
                }
                const quint32 entrySize = be32(moov, int(at));
                if (entrySize < 8 || at + entrySize > box.end()) {
                    walk.error = QStringLiteral(
                        "That MP4 file's sample table is "
                        "corrupt, so it will not be rewritten.");
                    return false;
                }
                at += entrySize;
            }
            continue;
        }
        if (type == "dref") {
            // version/flags + count + url/urn entries; only a
            // self-contained reference keeps the media in
            // this file, where the offset maths holds.
            if (box.bodySize() < 8) {
                walk.error = QStringLiteral(
                    "That MP4 file's data reference is corrupt, "
                    "so it will not be rewritten.");
                return false;
            }
            const quint32 count = be32(moov, int(box.bodyAt()) + 4);
            qint64 at = box.bodyAt() + 8;
            for (quint32 i = 0; i < count; ++i) {
                if (at + 12 > box.end()) {
                    walk.error = QStringLiteral(
                        "That MP4 file's data reference is "
                        "corrupt, so it will not be rewritten.");
                    return false;
                }
                const quint32 entrySize = be32(moov, int(at));
                const quint32 flags = be32(moov, int(at) + 8);
                if (entrySize < 12 || at + entrySize > box.end()) {
                    walk.error = QStringLiteral(
                        "That MP4 file's data reference is "
                        "corrupt, so it will not be rewritten.");
                    return false;
                }
                if (!(flags & 0x000001)) {
                    walk.error = QStringLiteral(
                        "That MP4 file's media lives in another "
                        "file, so it cannot be retagged here.");
                    return false;
                }
                at += entrySize;
            }
            continue;
        }
        if (type == "stco" || type == "co64") {
            const int entrySize = type == "stco" ? 4 : 8;
            if (box.bodySize() < 8) {
                walk.error = QStringLiteral(
                    "That MP4 file's chunk-offset table is "
                    "corrupt, so it will not be rewritten.");
                return false;
            }
            const quint32 count = be32(moov, int(box.bodyAt()) + 4);
            if (box.bodySize() != 8 + qint64(count) * entrySize) {
                walk.error = QStringLiteral(
                    "That MP4 file's chunk-offset table is "
                    "corrupt, so it will not be rewritten.");
                return false;
            }
            continue;
        }
        bool container = false;
        for (const QByteArray& c : containers)
            if (type == c) container = true;
        if (container && depth < 8
                && !walkMp4Moov(moov, box.bodyAt(), box.end(),
                                depth + 1, walk))
            return false;
    }
    return true;
}

ParsedMp4 parseMp4(QFile& file) {
    ParsedMp4 out;
    auto refuse = [&out](const QString& message) {
        out.error = message;
        return out;
    };
    auto readHead = [&file](qint64 at, qint64 count) {
        if (!file.seek(at)) return QByteArray();
        return file.read(count);
    };
    if (!parseMp4Boxes(0, file.size(), readHead, out.top,
                       out.error))
        return out;
    int moovCount = 0;
    bool fragmented = false;
    for (int i = 0; i < out.top.size(); ++i) {
        const QByteArray& type = out.top[i].type;
        if (type == "moov") { ++moovCount; out.moovIndex = i; }
        if (type == "moof" || type == "sidx" || type == "mfra")
            fragmented = true;
        if (type == "pssh")
            return refuse(QStringLiteral(
                "That MP4 file is encrypted (DRM), so it "
                "cannot be retagged here."));
    }
    if (fragmented)
        return refuse(QStringLiteral(
            "That MP4 file is fragmented (streaming layout), "
            "so its tags are read-only in Music for now."));
    if (moovCount == 0)
        return refuse(QStringLiteral(
            "That MP4 file has no movie box (moov), so it "
            "will not be rewritten."));
    if (moovCount > 1)
        return refuse(QStringLiteral(
            "That MP4 file has more than one movie box "
            "(moov), so it will not be rewritten."));
    const Mp4Box& moovBox = out.top[out.moovIndex];
    if (moovBox.size > kMaxTagBytes)
        return refuse(QStringLiteral(
            "That MP4 file's metadata is too large to "
            "rewrite safely."));
    if (!file.seek(moovBox.offset))
        return refuse(QStringLiteral(
            "Could not read that MP4 file's metadata."));
    out.moov = file.read(moovBox.size);
    if (out.moov.size() != moovBox.size)
        return refuse(QStringLiteral(
            "That MP4 file is truncated, so it will not be "
            "rewritten."));
    // Format label from the ftyp major brand, when present.
    out.format = QStringLiteral("MP4 atoms");
    for (const Mp4Box& box : out.top) {
        if (box.type != "ftyp" || box.bodySize() < 4) continue;
        if (!file.seek(box.bodyAt())) break;
        const QByteArray brand = file.read(4);
        if (brand.startsWith("M4A") || brand.startsWith("M4B")
                || brand.startsWith("M4P"))
            out.format = QStringLiteral("MP4/M4A atoms");
        break;
    }

    Mp4Walk walk;
    if (!walkMp4Moov(out.moov, moovBox.headerSize, moovBox.size,
                     0, walk))
        return refuse(walk.error);
    if (walk.ilstCount > 1)
        return refuse(QStringLiteral(
            "That MP4 file carries its tags in more than one "
            "place, so it will not be rewritten."));

    auto memHead = [&out](qint64 at, qint64 count) {
        return out.moov.mid(int(at), int(count));
    };
    if (!parseMp4Boxes(moovBox.headerSize, moovBox.size, memHead,
                       out.moovChildren, out.error))
        return out;
    for (int i = 0; i < out.moovChildren.size(); ++i) {
        const QByteArray& type = out.moovChildren[i].type;
        if (type == "udta" && out.udtaChild < 0) out.udtaChild = i;
        if (type == "meta" && out.metaChild < 0) out.metaChild = i;
    }
    const Mp4Box* metaBox = nullptr;
    if (out.udtaChild >= 0) {
        const Mp4Box& udta = out.moovChildren[out.udtaChild];
        if (!parseMp4Boxes(udta.bodyAt(), udta.end(), memHead,
                           out.udtaChildren, out.error))
            return out;
        for (int i = 0; i < out.udtaChildren.size(); ++i)
            if (out.udtaChildren[i].type == "meta"
                    && out.metaInUdta < 0)
                out.metaInUdta = i;
        if (out.metaInUdta >= 0)
            metaBox = &out.udtaChildren[out.metaInUdta];
    }
    if (!metaBox && out.metaChild >= 0)
        metaBox = &out.moovChildren[out.metaChild];
    if (metaBox) {
        if (metaBox->bodySize() < 4)
            return refuse(QStringLiteral(
                "That MP4 file's metadata box is corrupt, so "
                "it will not be rewritten."));
        out.metaVersionFlags = out.moov.mid(
            int(metaBox->bodyAt()), 4);
        if (!parseMp4Boxes(metaBox->bodyAt() + 4, metaBox->end(),
                           memHead, out.metaChildren, out.error))
            return out;
        for (int i = 0; i < out.metaChildren.size(); ++i)
            if (out.metaChildren[i].type == "ilst"
                    && out.ilstInMeta < 0)
                out.ilstInMeta = i;
    }
    // The one ilst the walk found must be the one on the
    // udta/meta (or moov/meta) path the rebuild rewrites;
    // anywhere else (a second udta, inside a trak) refuses
    // rather than leaving stale tags behind.
    if (walk.ilstCount == 1) {
        if (out.ilstInMeta < 0
                || out.metaChildren[out.ilstInMeta].offset
                       != walk.ilstAt)
            return refuse(QStringLiteral(
                "That MP4 file carries its tags in a place "
                "this editor does not rewrite, so it will "
                "not be changed."));
        const Mp4Box& ilst = out.metaChildren[out.ilstInMeta];
        if (!parseMp4Boxes(ilst.bodyAt(), ilst.end(), memHead,
                           out.ilstItems, out.error))
            return out;
    }

    // Current values, reader semantics: first title/album
    // wins, lists accumulate deduped, ©gen beats the gnre
    // index. An edited item whose children do not tile, or
    // whose data atom is too small to hold flags+locale,
    // refuses: replacing it would drop bytes the sheet
    // cannot show.
    QStringList indexedGenres;
    for (const Mp4Box& item : out.ilstItems) {
        const int fieldIndex = mp4EditedFieldIndex(item.type);
        const bool isGnre = item.type == "gnre";
        if (fieldIndex < 0 && !isGnre) continue; // preserved
        QVector<Mp4Box> children;
        if (!parseMp4Boxes(item.bodyAt(), item.end(), memHead,
                           children, out.error))
            return out;
        for (const Mp4Box& child : children) {
            if (child.type != "data") continue; // preserved
            if (child.bodySize() < 8)
                return refuse(QStringLiteral(
                    "One of that MP4 file's tag atoms is "
                    "corrupt, so it will not be rewritten."));
            const quint32 dataType =
                be32(out.moov, int(child.bodyAt())) & 0xFFFFFF;
            const QByteArray value = out.moov.mid(
                int(child.bodyAt()) + 8,
                int(child.bodySize()) - 8);
            if (fieldIndex == 7) {
                // trkn data: reserved u16, track u16, total
                // u16, reserved u16 (total/reserved may be
                // absent in short atoms). Too short to hold a
                // track number is corrupt: replacing it would
                // drop bytes the sheet cannot show.
                if (value.size() < 4)
                    return refuse(QStringLiteral(
                        "One of that MP4 file's tag atoms is "
                        "corrupt, so it will not be rewritten."));
                const int number = (quint8(value[2]) << 8)
                                 | quint8(value[3]);
                const int total = value.size() >= 6
                    ? (quint8(value[4]) << 8) | quint8(value[5])
                    : 0;
                if (out.fields.track.isEmpty()
                        && (number > 0 || total > 0)) {
                    out.fields.track = number > 0
                        ? QString::number(number) : QString();
                    if (total > 0)
                        out.fields.track += QLatin1Char('/')
                            + QString::number(total);
                }
            } else if (isGnre) {
                if (value.size() >= 2) {
                    const int id = ((quint8(value[0]) << 8)
                                    | quint8(value[1])) - 1;
                    const QString genre =
                        TrackTags::genreNameForId(id);
                    if (!genre.isEmpty())
                        indexedGenres = cleanList(
                            indexedGenres + QStringList{genre});
                }
            } else {
                const QString text = decodeMp4Text(value, dataType);
                for (const QString& part : text.split(QChar('\0')))
                    addDecodedValue(out.fields, fieldIndex, part);
            }
        }
    }
    if (out.fields.genres.isEmpty())
        out.fields.genres = indexedGenres;
    out.ok = true;
    return out;
}

// The rebuilt moov, or an empty array + error. Chunk offsets
// are patched in the rebuilt bytes (re-walked, so their
// locations are exact wherever udta sat).
QByteArray buildMp4Moov(const ParsedMp4& parsed, qint64 fileSize,
                        const TagEditor::Fields& fields,
                        QString& error) {
    const QByteArray& moov = parsed.moov;
    auto raw = [&moov](const Mp4Box& box) {
        return moov.mid(int(box.offset), int(box.size));
    };
    // Edited values per field, one data atom each (UTF-8).
    auto dataAtoms = [](const QStringList& values) {
        QByteArray out;
        for (const QString& value : values) {
            QByteArray body;
            appendBe32(body, 1); // type flags: UTF-8
            appendBe32(body, 0); // locale
            body += value.toUtf8();
            out += mp4Box(QByteArrayLiteral("data"), body);
        }
        return out;
    };
    const QStringList fieldValues[8] = {
        fields.title.isEmpty() ? QStringList{}
                               : QStringList{fields.title},
        fields.artists, fields.albumArtists,
        fields.album.isEmpty() ? QStringList{}
                               : QStringList{fields.album},
        fields.genres, fields.composers,
        fields.date.isEmpty() ? QStringList{}
                              : QStringList{fields.date},
        {}}; // track is binary, built in editedItem below
    // Non-data children of each edited item's first occurrence
    // survive beside the new data atoms.
    QByteArray nonData[8];
    bool seen[8] = {};
    auto memHead = [&moov](qint64 at, qint64 count) {
        return moov.mid(int(at), int(count));
    };
    for (const Mp4Box& item : parsed.ilstItems) {
        const int fieldIndex = mp4EditedFieldIndex(item.type);
        if (fieldIndex < 0 || seen[fieldIndex]) continue;
        seen[fieldIndex] = true;
        QVector<Mp4Box> children;
        QString ignored;
        if (!parseMp4Boxes(item.bodyAt(), item.end(), memHead,
                           children, ignored))
            continue; // parseMp4 already refused this shape
        for (const Mp4Box& child : children)
            if (child.type != "data") nonData[fieldIndex] += raw(child);
    }
    auto editedItem = [&](int fieldIndex) {
        QByteArray atoms;
        if (fieldIndex == 7) {
            const TrackParts track = parseTrack(fields.track);
            if (track.valid) {
                QByteArray value(8, '\0');
                value[2] = char(track.number >> 8);
                value[3] = char(track.number);
                value[4] = char(track.total >> 8);
                value[5] = char(track.total);
                QByteArray body;
                appendBe32(body, 0); // type flags: implicit
                appendBe32(body, 0); // locale
                body += value;
                atoms = mp4Box(QByteArrayLiteral("data"), body);
            }
            // A raw track cannot exist here (trkn is binary);
            // write() refuses an invalid newly entered one.
        } else {
            atoms = dataAtoms(fieldValues[fieldIndex]);
        }
        const QByteArray body = nonData[fieldIndex] + atoms;
        if (body.isEmpty()) return QByteArray(); // cleared: gone
        return mp4Box(mp4EditedType(fieldIndex), body);
    };
    QByteArray ilstBody;
    bool emitted[8] = {};
    for (const Mp4Box& item : parsed.ilstItems) {
        if (item.type == "gnre") continue; // synced into ©gen
        const int fieldIndex = mp4EditedFieldIndex(item.type);
        if (fieldIndex < 0) {
            ilstBody += raw(item); // preserved byte-for-byte
        } else if (!emitted[fieldIndex]) {
            emitted[fieldIndex] = true;
            ilstBody += editedItem(fieldIndex);
        } // duplicate edited items collapse into the first
    }
    for (int i = 0; i < 8; ++i)
        if (!emitted[i]) ilstBody += editedItem(i);
    const QByteArray ilst = mp4Box(QByteArrayLiteral("ilst"),
                                   ilstBody);

    QByteArray metaBody = parsed.metaVersionFlags.size() == 4
        ? parsed.metaVersionFlags : QByteArray(4, '\0');
    if (parsed.ilstInMeta >= 0 || !parsed.metaChildren.isEmpty()) {
        bool placed = false;
        for (int i = 0; i < parsed.metaChildren.size(); ++i) {
            if (i == parsed.ilstInMeta) {
                metaBody += ilst;
                placed = true;
            } else {
                metaBody += raw(parsed.metaChildren[i]);
            }
        }
        if (!placed) metaBody += ilst;
    } else {
        // New meta: an mdir hdlr, as iTunes/ffmpeg write.
        QByteArray hdlrBody(4, '\0');       // version/flags
        hdlrBody += QByteArray(4, '\0');    // pre-defined
        hdlrBody += QByteArrayLiteral("mdir");
        hdlrBody += QByteArray(12, '\0');   // reserved
        hdlrBody += QByteArray(1, '\0');    // empty name
        metaBody += mp4Box(QByteArrayLiteral("hdlr"), hdlrBody);
        metaBody += ilst;
    }
    const QByteArray meta = mp4Box(QByteArrayLiteral("meta"),
                                   metaBody);

    QByteArray udta;
    if (parsed.udtaChild >= 0) {
        QByteArray udtaBody;
        bool placed = false;
        for (int i = 0; i < parsed.udtaChildren.size(); ++i) {
            if (i == parsed.metaInUdta) {
                udtaBody += meta;
                placed = true;
            } else {
                udtaBody += raw(parsed.udtaChildren[i]);
            }
        }
        if (!placed) udtaBody += meta;
        udta = mp4Box(QByteArrayLiteral("udta"), udtaBody);
    }

    QByteArray moovBody;
    bool placed = false;
    for (int i = 0; i < parsed.moovChildren.size(); ++i) {
        if (i == parsed.udtaChild) {
            moovBody += udta;
            placed = true;
        } else if (parsed.udtaChild < 0
                   && i == parsed.metaChild) {
            moovBody += meta;
            placed = true;
        } else {
            moovBody += raw(parsed.moovChildren[i]);
        }
    }
    if (!placed)
        moovBody += parsed.udtaChild >= 0
            ? udta
            : mp4Box(QByteArrayLiteral("udta"), meta);
    QByteArray newMoov = mp4Box(QByteArrayLiteral("moov"),
                                moovBody);

    // Patch chunk offsets for the moov size delta. The old
    // moov's absolute span decides: before it, untouched;
    // at/after its end, shifted; inside it, corrupt.
    const Mp4Box& oldMoov = parsed.top[parsed.moovIndex];
    const qint64 delta = newMoov.size() - oldMoov.size;
    if (delta != 0) {
        // Re-walk the rebuilt moov for stco/co64 locations.
        struct OffsetBox { qint64 entriesAt; int count;
                           bool is64; };
        QVector<OffsetBox> offsetBoxes;
        std::function<bool(qint64, qint64, int)> collect =
            [&](qint64 start, qint64 end, int depth) {
            QVector<Mp4Box> boxes;
            QString ignored;
            auto head = [&newMoov](qint64 at, qint64 count) {
                return newMoov.mid(int(at), int(count));
            };
            if (!parseMp4Boxes(start, end, head, boxes, ignored))
                return false;
            static const QByteArray containers[] = {
                QByteArrayLiteral("trak"),
                QByteArrayLiteral("mdia"),
                QByteArrayLiteral("minf"),
                QByteArrayLiteral("stbl"),
                QByteArrayLiteral("edts"),
                QByteArrayLiteral("dinf"),
                QByteArrayLiteral("udta")};
            for (const Mp4Box& box : boxes) {
                if (box.type == "stco" || box.type == "co64") {
                    offsetBoxes.append(
                        {box.bodyAt() + 8,
                         int(be32(newMoov, int(box.bodyAt()) + 4)),
                         box.type == "co64"});
                } else if (box.type == "meta") {
                    if (depth < 8
                            && !collect(box.bodyAt() + 4,
                                        box.end(), depth + 1))
                        return false;
                } else {
                    for (const QByteArray& c : containers)
                        if (box.type == c && depth < 8
                                && !collect(box.bodyAt(), box.end(),
                                            depth + 1))
                            return false;
                }
            }
            return true;
        };
        if (!collect(8, newMoov.size(), 0)) {
            error = QStringLiteral(
                "That MP4 file's metadata could not be "
                "rebuilt safely, so nothing was changed.");
            return {};
        }
        for (const OffsetBox& offsetBox : offsetBoxes) {
            for (int i = 0; i < offsetBox.count; ++i) {
                const qint64 at = offsetBox.entriesAt
                    + qint64(i) * (offsetBox.is64 ? 8 : 4);
                quint64 entry = be32(newMoov, int(at));
                if (offsetBox.is64)
                    entry = (entry << 32)
                          | be32(newMoov, int(at) + 4);
                if (entry >= quint64(oldMoov.offset)
                        && entry < quint64(oldMoov.end())) {
                    error = QStringLiteral(
                        "That MP4 file has a chunk offset "
                        "pointing inside its own metadata, so "
                        "it is corrupt and will not be "
                        "rewritten.");
                    return {};
                }
                if (entry >= quint64(fileSize)) {
                    error = QStringLiteral(
                        "That MP4 file has a chunk offset "
                        "pointing past the end of the file, so "
                        "it is corrupt and will not be "
                        "rewritten.");
                    return {};
                }
                if (entry < quint64(oldMoov.end())) continue;
                const qint64 shifted = qint64(entry) + delta;
                if (shifted < 0
                        || (!offsetBox.is64
                            && shifted > 0xFFFFFFFFLL)) {
                    error = QStringLiteral(
                        "That MP4 file's chunk offsets cannot "
                        "be shifted safely, so nothing was "
                        "changed.");
                    return {};
                }
                if (offsetBox.is64) {
                    const quint64 v = quint64(shifted);
                    for (int b = 0; b < 8; ++b)
                        newMoov[int(at) + b] =
                            char(v >> (8 * (7 - b)));
                } else {
                    const quint32 v = quint32(shifted);
                    for (int b = 0; b < 4; ++b)
                        newMoov[int(at) + b] =
                            char(v >> (8 * (3 - b)));
                }
            }
        }
    }
    return newMoov;
}

// ---- sniffing --------------------------------------------------------
enum class Kind { Id3, NewId3, Flac, Ogg, Wav, Mp4, Unsupported };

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
    if (head.startsWith("OggS")) return Kind::Ogg;
    if (head.startsWith("RIFF")) return Kind::Wav;
    if (head.startsWith("RIFX") || head.startsWith("RF64")) {
        reason = QStringLiteral(
            "Big-endian (RIFX) and RF64 WAV tags are read-only "
            "in Music for now, so this file cannot be "
            "retagged here.");
        return Kind::Unsupported;
    }
    // MP4 family: first box is usually ftyp, but moov-first
    // (and free/skip/mdat-first) is legal; parseMp4 validates
    // the box structure before trusting anything.
    if (head.size() >= 8
            && (head.mid(4, 4) == "ftyp" || head.mid(4, 4) == "moov"
                || head.mid(4, 4) == "free" || head.mid(4, 4) == "skip"
                || head.mid(4, 4) == "mdat"))
        return Kind::Mp4;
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
    // Canonical when they parse; a file's own unparseable
    // date/track stays verbatim (see validateFields).
    out.date = canonicalDate(fields.date);
    out.track = canonicalTrack(fields.track);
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
    case Kind::Ogg: {
        const ParsedOgg parsed = parseOgg(file);
        if (!parsed.ok) { info.reason = parsed.error; return info; }
        info.supported = true;
        info.format = parsed.format;
        info.fields = normalize(parsed.comment.fields);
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
        if (info.fields.date.isEmpty())
            info.fields.date = parsed.infoFields.date;
        if (info.fields.track.isEmpty())
            info.fields.track = parsed.infoFields.track;
        info.fields = normalize(info.fields);
        return info;
    }
    case Kind::Mp4: {
        const ParsedMp4 parsed = parseMp4(file);
        if (!parsed.ok) { info.reason = parsed.error; return info; }
        info.supported = true;
        info.format = parsed.format;
        info.fields = normalize(parsed.fields);
        return info;
    }
    }
    return info;
}

Result write(const QString& path, const Fields& rawFields,
             qint64 expectedSize, qint64 expectedMtimeMs) {
    Result result;
    const Fields fields = normalize(rawFields);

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
    // Validate against the file's current values: an unchanged
    // unparseable date/track already in the file is kept
    // verbatim; a newly entered invalid one refuses here,
    // before anything is written.
    const Info existing = inspect(target);
    if (!existing.supported) {
        result.error = existing.reason;
        return result;
    }
    const QString invalid = validateFields(fields, existing.fields);
    if (!invalid.isEmpty()) { result.error = invalid; return result; }
    // ID3v2.2/v2.3 date frames hold a year, a day/month and an
    // hour/minute -- no seconds, no timezone. Refuse a date
    // they cannot hold rather than truncating it silently.
    auto datePrecisionError = [&fields](int major) -> QString {
        if (major >= 4) return {};
        const DateParts date = parseDate(fields.date);
        if (date.valid && (date.second >= 0 || !date.zone.isEmpty()))
            return QStringLiteral(
                "This file's ID3v2.%1 tag stores a date only to "
                "the minute, with no timezone, so \u201c%2\u201d "
                "cannot be written without losing part of it. "
                "Drop the seconds/timezone, or clear the date.")
                .arg(major).arg(fields.date);
        return {};
    };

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
        const QByteArray comment = buildCommentBody(
            parsed.vendor, parsed.preservedEntries, fields);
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
    } else if (kind == Kind::Ogg) {
        const ParsedOgg parsed = parseOgg(file);
        if (!parsed.ok) return fail(parsed.error);
        QByteArray packet = parsed.opus
            ? QByteArrayLiteral("OpusTags")
            : QByteArray("\x03vorbis", 7);
        packet += buildCommentBody(parsed.comment.vendor,
                                   parsed.comment.preservedEntries,
                                   fields);
        // Vorbis framing byte; OpusTags trailing padding bytes
        // the original packet carried survive after the entries.
        packet += parsed.opus ? parsed.comment.trailing
                              : QByteArray(1, '\x01');
        // Paginate the comment packet: 255-byte segments (a
        // trailing zero segment when it ends on a boundary),
        // at most 255 segments to a page.
        QVector<quint8> segments;
        for (qint64 left = packet.size(); ; left -= 255) {
            if (left >= 255) {
                segments.append(255);
                if (left == 255) segments.append(0);
                if (left <= 255) break;
            } else {
                segments.append(quint8(left));
                break;
            }
        }
        struct OutPage {
            quint8 flags = 0;
            qint64 granule = 0;
            QVector<quint8> segments;
            QByteArray data;
        };
        QVector<OutPage> region;
        const OggPage& firstPage =
            parsed.pages[parsed.regionStartPage];
        const OggPage& lastPage =
            parsed.pages[parsed.regionEndPage];
        const bool regionIsLast =
            parsed.regionEndPage == parsed.pages.size() - 1;
        // Prefix segments sharing the first region page belong
        // to packet 1, which completes there: granule 0, its
        // BOS/continued flags kept, EOS (if any) moves on.
        if (parsed.prefixSegments > 0) {
            OutPage prefix;
            prefix.flags = firstPage.flags & quint8(0x03);
            prefix.granule = 0;
            prefix.segments = firstPage.segments.mid(
                0, parsed.prefixSegments);
            qint64 bytes = 0;
            for (quint8 s : prefix.segments) bytes += s;
            prefix.data = oggPageData(file, firstPage).left(
                int(bytes));
            if (prefix.data.size() != bytes)
                return fail(QStringLiteral(
                    "Could not copy the file while saving tags; "
                    "the original is unchanged."));
            region.append(prefix);
        }
        qint64 packetAt = 0;
        for (int at = 0; at < segments.size(); at += 255) {
            OutPage page;
            page.flags = at > 0 ? quint8(0x01) : quint8(0);
            page.granule = 0;
            page.segments = segments.mid(at, 255);
            qint64 bytes = 0;
            for (quint8 s : page.segments) bytes += s;
            page.data = packet.mid(int(packetAt), int(bytes));
            packetAt += bytes;
            region.append(page);
        }
        // Tail segments sharing the last region page belong to
        // the following packet(s). When that page's granule is
        // 0 (the usual comment + setup header page) and they
        // fit, they ride on the last comment page exactly as
        // before; otherwise they get their own page with the
        // original granule, so comment pages stay granule 0
        // and no granule position moves.
        QVector<quint8> tailSegments = lastPage.segments.mid(
            parsed.tailStartSegment);
        if (!tailSegments.isEmpty()) {
            qint64 tailSkip = 0;
            for (int i = 0; i < parsed.tailStartSegment; ++i)
                tailSkip += lastPage.segments[i];
            const QByteArray tailData = oggPageData(file, lastPage)
                .mid(int(tailSkip));
            qint64 tailBytes = 0;
            for (quint8 s : tailSegments) tailBytes += s;
            if (tailData.size() != tailBytes)
                return fail(QStringLiteral(
                    "Could not copy the file while saving tags; "
                    "the original is unchanged."));
            OutPage& lastComment = region.last();
            if (lastPage.granule == 0
                    && lastComment.segments.size()
                           + tailSegments.size() <= 255) {
                lastComment.segments += tailSegments;
                lastComment.data += tailData;
            } else {
                OutPage tail;
                tail.granule = lastPage.granule;
                tail.segments = tailSegments;
                tail.data = tailData;
                region.append(tail);
            }
        }
        if (regionIsLast) region.last().flags |= quint8(0x04);
        // Pages before the region, byte-for-byte.
        if (!copyRange(file, out, 0, firstPage.offset))
            return fail(QStringLiteral(
                "Could not copy the file while saving tags; the "
                "original is unchanged."));
        quint32 sequence = firstPage.sequence;
        for (const OutPage& page : region) {
            if (!writeAll(out, buildOggPage(
                        page.flags, page.granule, parsed.serial,
                        sequence++, page.segments, page.data)))
                return fail(QStringLiteral(
                    "Could not save the tags: %1")
                    .arg(out.errorString()));
        }
        // Pages after the region: byte-for-byte when the page
        // count is unchanged, otherwise only the sequence
        // number and CRC are patched.
        const qint64 delta = qint64(region.size())
            - (parsed.regionEndPage - parsed.regionStartPage + 1);
        for (int i = parsed.regionEndPage + 1;
             i < parsed.pages.size(); ++i) {
            const OggPage& page = parsed.pages[i];
            if (delta == 0) {
                if (!copyRange(file, out, page.offset,
                               page.offset + page.size))
                    return fail(QStringLiteral(
                        "Could not copy the audio while saving "
                        "tags; the original is unchanged."));
                continue;
            }
            if (!file.seek(page.offset))
                return fail(QStringLiteral(
                    "Could not copy the audio while saving tags; "
                    "the original is unchanged."));
            QByteArray raw = file.read(page.size);
            if (raw.size() != page.size)
                return fail(QStringLiteral(
                    "Could not copy the audio while saving tags; "
                    "the original is unchanged."));
            const qint64 shifted = qint64(page.sequence) + delta;
            if (shifted < 0 || shifted > 0xFFFFFFFFLL)
                return fail(QStringLiteral(
                    "That Ogg file's page sequence cannot be "
                    "renumbered safely, so nothing was changed."));
            for (int b = 0; b < 4; ++b)
                raw[18 + b] = char(quint32(shifted) >> (8 * b));
            const quint32 crc = oggCrc(raw);
            for (int b = 0; b < 4; ++b)
                raw[22 + b] = char(crc >> (8 * b));
            if (!writeAll(out, raw))
                return fail(QStringLiteral(
                    "Could not save the tags: %1")
                    .arg(out.errorString()));
        }
        result.format = parsed.format;
    } else if (kind == Kind::Wav) {
        const ParsedWav parsed = parseWav(file);
        if (!parsed.ok) return fail(parsed.error);
        ParsedId3 id3 = parsed.id3;
        if (parsed.id3Index < 0) {
            id3.ok = true;
            id3.major = 4;
        }
        const QString precision = datePrecisionError(id3.major);
        if (!precision.isEmpty()) return fail(precision);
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
    } else if (kind == Kind::Mp4) {
        const ParsedMp4 parsed = parseMp4(file);
        if (!parsed.ok) return fail(parsed.error);
        QString buildError;
        const QByteArray newMoov = buildMp4Moov(
            parsed, file.size(), fields, buildError);
        if (newMoov.isEmpty()) return fail(buildError);
        // Top-level boxes in order: moov replaced, every
        // other box (ftyp, free, mdat, ...) stream-copied
        // byte-for-byte; chunk offsets were patched for the
        // moov size delta inside buildMp4Moov.
        for (int i = 0; i < parsed.top.size(); ++i) {
            const Mp4Box& box = parsed.top[i];
            const bool copied = i == parsed.moovIndex
                ? writeAll(out, newMoov)
                : copyRange(file, out, box.offset, box.end());
            if (!copied)
                return fail(QStringLiteral(
                    "Could not copy the file while saving tags; "
                    "the original is unchanged."));
        }
        result.format = parsed.format;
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
        const QString precision = datePrecisionError(parsed.major);
        if (!precision.isEmpty()) return fail(precision);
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
