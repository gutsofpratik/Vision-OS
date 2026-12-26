#include "lyrics.h"

#include <QFile>
#include <QFileInfo>
#include <QStringDecoder>
#include <algorithm>
#include <limits>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
// Caps: lyrics are text; anything past these is a corrupt tag, not a
// song. Reads stay bounded no matter what a header claims.
constexpr qint64 kMaxTextBytes = 1024 * 1024;  // one lyrics value
constexpr qint64 kMaxTagBytes = 16 * 1024 * 1024; // ID3 tag / MP4 walk
constexpr int kMaxLines = 5000;

// Security batch426: open only a regular file, never blocking.
// The track and its .lrc sidecar come from a downloaded/shared
// music folder: a planted FIFO (or symlink to one) at either
// path made QFile::open() block until a writer appears, on the
// GUI thread at track change, and a /dev/zero symlink fed the
// bounded read junk. O_NONBLOCK makes the open itself return
// at once for a FIFO, fstat then proves regular-file-ness on
// the opened descriptor (no check-then-open swap window), and
// anything else is refused so embedded/sidecar fallback applies.
bool openRegularFile(QFile& file, const QString& path) {
    const QByteArray encoded = QFile::encodeName(path);
    const int fd = ::open(encoded.constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return false;
    }
    file.setFileName(path);
    if (!file.open(fd, QIODevice::ReadOnly,
                   QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    return true;
}

bool allDigits(const QString& s) {
    // ASCII only (batch628): QChar::isDigit() also accepts
    // non-ASCII decimal digits, which QString::toInt() then
    // reads as 0 -- an Arabic-Indic stamp silently synced its
    // line at 0:00 instead of not being a timestamp at all.
    if (s.isEmpty()) return false;
    for (QChar c : s)
        if (c < QLatin1Char('0') || c > QLatin1Char('9'))
            return false;
    return true;
}

// "mm:ss", "mm:ss.f" (1-3 fraction digits) or "mm:ss:ff".
// Returns milliseconds, or -1 when the tag is not a timestamp.
qint64 parseTimestamp(const QString& tag) {
    const int colon = tag.indexOf(QLatin1Char(':'));
    if (colon <= 0 || colon > 3) return -1;
    const QString minutes = tag.left(colon);
    QString rest = tag.mid(colon + 1);
    if (!allDigits(minutes) || rest.size() < 2
            || !allDigits(rest.left(2)))
        return -1;
    const int secs = rest.left(2).toInt();
    if (secs >= 60) return -1;
    qint64 ms = (qint64(minutes.toInt()) * 60 + secs) * 1000;
    rest = rest.mid(2);
    if (rest.isEmpty()) return ms;
    if (rest.size() < 2 || (rest[0] != QLatin1Char('.')
                            && rest[0] != QLatin1Char(':')))
        return -1;
    const QString frac = rest.mid(1);
    if (frac.size() > 3 || !allDigits(frac)) return -1;
    int scale = 100;
    for (int i = 1; i < frac.size(); ++i) scale /= 10;
    return ms + frac.toInt() * scale;
}

// Strip enhanced-LRC word tags: <mm:ss.xx>word<mm:ss.xx>word.
QString stripWordTags(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size();) {
        if (text[i] == QLatin1Char('<')) {
            const int close = text.indexOf(QLatin1Char('>'), i + 1);
            if (close > i + 1
                    && parseTimestamp(text.mid(i + 1, close - i - 1)) >= 0) {
                i = close + 1;
                continue;
            }
        }
        out += text[i++];
    }
    return out;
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

// Length of the NUL-terminated string at the start of bytes,
// terminator included, or -1 when unterminated.
int terminatedLength(const QByteArray& bytes, int encoding) {
    if (encoding == 1 || encoding == 2) {
        for (int i = 0; i + 1 < bytes.size(); i += 2)
            if (bytes[i] == '\0' && bytes[i + 1] == '\0') return i + 2;
        return -1;
    }
    const int at = bytes.indexOf('\0');
    return at < 0 ? -1 : at + 1;
}

// Sidecar / plain text bytes: UTF-16 by BOM, else UTF-8 with a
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

quint32 be32(const QByteArray& b, int at) {
    return (quint32(quint8(b[at])) << 24) | (quint32(quint8(b[at + 1])) << 16)
         | (quint32(quint8(b[at + 2])) << 8) | quint32(quint8(b[at + 3]));
}
quint32 le32(const QByteArray& b, int at) {
    return quint32(quint8(b[at])) | (quint32(quint8(b[at + 1])) << 8)
         | (quint32(quint8(b[at + 2])) << 16)
         | (quint32(quint8(b[at + 3])) << 24);
}

// ---- ID3v2 (USLT/SYLT) ------------------------------------------------
// SYLT (synced, millisecond timestamps) beats USLT; timestamp format
// 1 (MPEG frames) cannot be converted honestly without the frame
// duration, so such frames are skipped and USLT still applies.
// base: ID3 tag offset (0, or inside a WAV "id3 " chunk).
Lyrics::Document fromId3(QFile& file, qint64 base = 0) {
    file.seek(base);
    const QByteArray head = file.read(10);
    if (head.size() < 10 || !head.startsWith("ID3")) return {};
    const int major = quint8(head[3]);
    if (major < 2 || major > 4) return {};
    const quint8 flags = quint8(head[5]);
    qint64 tagSize = 0; // syncsafe
    for (int i = 6; i < 10; ++i) {
        if (quint8(head[i]) & 0x80) return {}; // not syncsafe: corrupt
        tagSize = (tagSize << 7) | (quint8(head[i]) & 0x7F);
    }
    tagSize = qMin(tagSize, kMaxTagBytes);
    QByteArray tag = file.read(tagSize);
    if (flags & 0x80) { // unsynchronisation: FF 00 -> FF
        QByteArray clean;
        clean.reserve(tag.size());
        for (int i = 0; i < tag.size(); ++i) {
            clean += tag[i];
            if (quint8(tag[i]) == 0xFF && i + 1 < tag.size()
                    && tag[i + 1] == '\0')
                ++i;
        }
        tag = clean;
    }
    int at = 0;
    if ((flags & 0x40) && major >= 3) { // extended header
        if (tag.size() < 4) return {};
        const qint64 ext = major == 4
            ? ((qint64(quint8(tag[0]) & 0x7F) << 21)
               | (qint64(quint8(tag[1]) & 0x7F) << 14)
               | (qint64(quint8(tag[2]) & 0x7F) << 7)
               | (quint8(tag[3]) & 0x7F))
            : qint64(be32(tag, 0)) + 4;
        if (ext < 4 || ext > tag.size()) return {};
        at = int(ext);
    }
    Lyrics::Document syncedDoc;
    QString plain;
    while (at < tag.size()) {
        QString id;
        qint64 frameSize = 0;
        int headerSize = 0;
        if (major == 2) {
            if (at + 6 > tag.size()) break;
            id = QString::fromLatin1(tag.mid(at, 3));
            frameSize = (qint64(quint8(tag[at + 3])) << 16)
                      | (qint64(quint8(tag[at + 4])) << 8)
                      | quint8(tag[at + 5]);
            headerSize = 6;
        } else {
            if (at + 10 > tag.size()) break;
            id = QString::fromLatin1(tag.mid(at, 4));
            if (major == 4) {
                for (int i = 0; i < 4; ++i) {
                    if (quint8(tag[at + 4 + i]) & 0x80) { frameSize = -1; break; }
                    frameSize = (frameSize << 7)
                              | (quint8(tag[at + 4 + i]) & 0x7F);
                }
            } else {
                frameSize = be32(tag, at + 4);
            }
            headerSize = 10;
        }
        if (id.trimmed().isEmpty() || frameSize < 0) break; // padding
        const int bodyAt = at + headerSize;
        if (bodyAt + frameSize > tag.size()) break; // truncated frame
        const QByteArray body = tag.mid(bodyAt, int(frameSize));
        const bool isUslt = id == QStringLiteral("USLT")
                         || id == QStringLiteral("ULT");
        const bool isSylt = id == QStringLiteral("SYLT")
                         || id == QStringLiteral("SLT");
        if ((isUslt || isSylt) && body.size() >= 4
                && frameSize <= kMaxTextBytes) {
            const int encoding = quint8(body[0]);
            int pos = 4; // encoding + language
            if (isSylt) {
                if (body.size() < 6) { at = bodyAt + int(frameSize); continue; }
                const int timeFormat = quint8(body[4]);
                pos = 6; // + timestamp format + content type
                const int desc = terminatedLength(body.mid(pos), encoding);
                if (desc < 0) { at = bodyAt + int(frameSize); continue; }
                pos += desc;
                if (timeFormat == 2 && syncedDoc.isEmpty()) {
                    QVector<Lyrics::Line> lines;
                    while (pos < body.size()
                           && lines.size() < kMaxLines) {
                        const int len = terminatedLength(
                            body.mid(pos), encoding);
                        if (len < 0 || pos + len + 4 > body.size()) break;
                        const QString text = decodeId3Text(
                            body.mid(pos, len - (encoding >= 1 && encoding <= 2 ? 2 : 1)),
                            encoding).trimmed();
                        const qint64 timeMs = be32(body, pos + len);
                        lines.append({timeMs, text});
                        pos += len + 4;
                    }
                    bool anyText = false;
                    for (const auto& line : lines)
                        anyText = anyText || !line.text.isEmpty();
                    if (anyText) {
                        std::stable_sort(lines.begin(), lines.end(),
                            [](const Lyrics::Line& a, const Lyrics::Line& b) {
                                return a.timeMs < b.timeMs;
                            });
                        syncedDoc.synced = true;
                        syncedDoc.lines = lines;
                    }
                }
            } else if (plain.isEmpty()) {
                const int desc = terminatedLength(body.mid(pos), encoding);
                if (desc >= 0)
                    plain = decodeId3Text(body.mid(pos + desc), encoding);
            }
        }
        at = bodyAt + int(frameSize);
    }
    if (!syncedDoc.isEmpty()) return syncedDoc;
    return Lyrics::parseText(plain);
}

// ---- Vorbis comments (FLAC block / Ogg packet) ------------------------
// Body: vendor string + counted KEY=value entries (UTF-8). Shared by
// the FLAC metadata block and the Ogg Vorbis/Opus comment packet.
Lyrics::Document fromVorbisComment(const QByteArray& body) {
    if (body.size() < 8) return {};
    int pos = 0;
    const quint32 vendorLen = le32(body, pos); pos += 4;
    if (pos + qint64(vendorLen) + 4 > body.size()) return {};
    pos += int(vendorLen);
    const quint32 count = le32(body, pos); pos += 4;
    QString best;
    for (quint32 i = 0; i < count && pos + 4 <= body.size(); ++i) {
        const quint32 entryLen = le32(body, pos); pos += 4;
        if (pos + qint64(entryLen) > body.size()) break;
        const QString entry = QString::fromUtf8(
            body.mid(pos, int(entryLen)));
        pos += int(entryLen);
        const int eq = entry.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString key = entry.left(eq).toUpper();
        if (key == QStringLiteral("LYRICS")
                || key == QStringLiteral("UNSYNCEDLYRICS")
                || key == QStringLiteral("UNSYNCED LYRICS")) {
            // LYRICS wins over the unsynced spellings; a
            // value with LRC timestamps parses as synced.
            if (key == QStringLiteral("LYRICS") || best.isEmpty())
                best = entry.mid(eq + 1);
        }
    }
    return Lyrics::parseText(best.left(kMaxTextBytes));
}

Lyrics::Document fromFlac(QFile& file) {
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
            if (length > 4 * kMaxTextBytes) return {};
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

Lyrics::Document fromOgg(QFile& file) {
    return fromVorbisComment(oggCommentBody(file));
}

// ---- WAV (RIFF/RIFX/RF64) ---------------------------------------------
// Lyrics live in an embedded ID3v2 "id3 " chunk (what taggers write);
// a LIST INFO "ILYR" entry (non-standard, some taggers) is the
// fallback. ICMT comments are not lyrics and are never shown as such.
// Chunks are seek-walked (data is skipped, incl. RF64 ds64 sizes), so
// tags after the audio are found without reading it.
Lyrics::Document fromWav(QFile& file) {
    file.seek(0);
    const QByteArray head = file.read(12);
    if (head.size() < 12 || head.mid(8, 4) != "WAVE") return {};
    const bool bigEndian = head.startsWith("RIFX");
    const bool rf64 = head.startsWith("RF64");
    if (!bigEndian && !rf64 && !head.startsWith("RIFF")) return {};
    auto u32 = [&](const QByteArray& b, int at) {
        return bigEndian ? be32(b, at) : le32(b, at);
    };
    qint64 dataSize64 = -1;
    qint64 id3At = -1;
    QString infoLyrics;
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
                    if (list.mid(int(sub), 4) == "ILYR"
                            && infoLyrics.isEmpty()
                            && subSize <= kMaxTextBytes)
                        infoLyrics = decodeTextBytes(
                            list.mid(int(sub) + 8, int(subSize)));
                    sub += 8 + subSize + (subSize & 1);
                }
            }
        }
        at = bodyAt + size + (size & 1);
    }
    if (id3At >= 0) {
        Lyrics::Document doc = fromId3(file, id3At);
        if (!doc.isEmpty()) return doc;
    }
    const int nul = infoLyrics.indexOf(QChar('\0'));
    if (nul >= 0) infoLyrics.truncate(nul);
    return Lyrics::parseText(infoLyrics);
}

// ---- MP4/M4A ©lyr ------------------------------------------------------
// Seek-walk boxes to moov/udta/meta/ilst/©lyr/data. © is 0xA9 in the
// box type. mdat is skipped by seeking, never read.
Lyrics::Document walkMp4(QFile& file, qint64 start, qint64 end,
                         int depth) {
    qint64 at = start;
    for (int boxes = 0; boxes < 256 && at + 8 <= end; ++boxes) {
        if (!file.seek(at)) return {};
        const QByteArray head = file.read(8);
        if (head.size() < 8) return {};
        qint64 size = be32(head, 0);
        const QByteArray type = head.mid(4, 4);
        qint64 headerSize = 8;
        if (size == 1) { // 64-bit largesize
            const QByteArray ext = file.read(8);
            if (ext.size() < 8) return {};
            size = (qint64(be32(ext, 0)) << 32) | be32(ext, 4);
            headerSize = 16;
        } else if (size == 0) {
            size = end - at; // extends to end of parent/file
        }
        if (size < headerSize || at + size > end) return {};
        const qint64 bodyAt = at + headerSize;
        const qint64 bodyEnd = at + size;
        if (depth < 8 && (type == "moov" || type == "udta"
                          || type == "ilst")) {
            Lyrics::Document doc = walkMp4(file, bodyAt, bodyEnd, depth + 1);
            if (!doc.isEmpty()) return doc;
        } else if (depth < 8 && type == "meta") {
            // meta carries 4 bytes of version/flags before its boxes.
            Lyrics::Document doc = walkMp4(file, bodyAt + 4, bodyEnd,
                                           depth + 1);
            if (!doc.isEmpty()) return doc;
        } else if (type == QByteArray("\xA9lyr", 4)) {
            // Children: a "data" box (type flags + locale + text).
            qint64 child = bodyAt;
            while (child + 8 <= bodyEnd) {
                if (!file.seek(child)) return {};
                const QByteArray chead = file.read(8);
                if (chead.size() < 8) return {};
                const qint64 csize = be32(chead, 0);
                if (csize < 8 || child + csize > bodyEnd) return {};
                if (chead.mid(4, 4) == "data" && csize > 16) {
                    const qint64 textBytes = qMin(csize - 16, kMaxTextBytes);
                    if (!file.seek(child + 8)) return {};
                    const QByteArray flags = file.read(8);
                    const QByteArray text = file.read(textBytes);
                    const quint32 dataType = flags.size() == 8
                        ? be32(flags, 0) & 0xFFFFFF : 1;
                    QString value = dataType == 2
                        ? decodeUtf16(text, true)
                        : decodeTextBytes(text);
                    const int nul = value.indexOf(QChar('\0'));
                    if (nul >= 0) value.truncate(nul);
                    return Lyrics::parseText(value);
                }
                child += csize;
            }
            return {};
        }
        at += size;
    }
    return {};
}

Lyrics::Document fromMp4(QFile& file) {
    return walkMp4(file, 0, file.size(), 0);
}
} // namespace

namespace Lyrics {

int Document::indexAt(qint64 positionMs) const {
    if (!synced || lines.isEmpty()) return -1;
    int lo = 0, hi = lines.size();
    while (lo < hi) { // first line starting after positionMs
        const int mid = lo + (hi - lo) / 2;
        if (lines[mid].timeMs <= positionMs) lo = mid + 1;
        else hi = mid;
    }
    return lo - 1;
}

Document parseText(const QString& raw) {
    Document doc;
    if (raw.trimmed().isEmpty()) return doc;
    QString text = raw;
    if (!text.isEmpty() && text[0] == QChar(0xFEFF)) text.remove(0, 1);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    qint64 offsetMs = 0;
    QVector<Line> syncedLines;
    QStringList plainLines;
    const QStringList rows = text.split(QLatin1Char('\n'));
    for (QString row : rows) {
        if (row.endsWith(QLatin1Char('\r'))) row.chop(1);
        QVector<qint64> stamps;
        QString rest = row;
        // Leading [tag] groups: timestamps and/or metadata.
        while (rest.startsWith(QLatin1Char('['))) {
            const int close = rest.indexOf(QLatin1Char(']'));
            if (close <= 1) break;
            const QString tag = rest.mid(1, close - 1).trimmed();
            const qint64 stamp = parseTimestamp(tag);
            if (stamp >= 0) {
                stamps.append(stamp);
                rest = rest.mid(close + 1);
                continue;
            }
            const int colon = tag.indexOf(QLatin1Char(':'));
            if (colon <= 0) break; // e.g. [Chorus]: lyric text
            const QString key = tag.left(colon).trimmed().toLower();
            const QString value = tag.mid(colon + 1).trimmed();
            bool known = true;
            if (key == QStringLiteral("ti")) doc.title = value;
            else if (key == QStringLiteral("ar")) doc.artist = value;
            else if (key == QStringLiteral("offset")) {
                bool ok = false;
                const qint64 parsed = value.toLongLong(&ok);
                if (ok) offsetMs = parsed;
            } else if (key == QStringLiteral("al")
                       || key == QStringLiteral("by")
                       || key == QStringLiteral("length")
                       || key == QStringLiteral("re")
                       || key == QStringLiteral("ve")
                       || key == QStringLiteral("au")
                       || key == QStringLiteral("lr")
                       || key == QStringLiteral("id")
                       || key == QStringLiteral("#")) {
                // Recognised metadata, not shown.
            } else {
                known = false;
            }
            if (!known) break;
            rest = rest.mid(close + 1);
        }
        const QString lyric = stripWordTags(rest).trimmed();
        if (!stamps.isEmpty()) {
            for (qint64 stamp : stamps)
                if (syncedLines.size() < kMaxLines)
                    syncedLines.append({stamp, lyric});
        } else if (!row.trimmed().isEmpty()
                   || !plainLines.isEmpty()) {
            // Untimestamped rows only survive when the whole
            // document is plain (decided below); a row that was
            // pure metadata leaves lyric empty and is dropped.
            if (!(lyric.isEmpty() && row.trimmed().startsWith(
                      QLatin1Char('['))))
                plainLines.append(lyric);
        }
    }
    if (!syncedLines.isEmpty()) {
        bool anyText = false;
        for (const Line& line : syncedLines)
            anyText = anyText || !line.text.isEmpty();
        if (!anyText) return {};
        // [offset:+500] shifts lyrics 500 ms earlier (the LRC
        // convention); clamp so no line starts before the track.
        // Saturate the shift (batch628): offsetMs is file-
        // controlled, and timeMs - LLONG_MIN signed-overflowed
        // (UB) and wrapped to a clamped 0, syncing every line
        // to the track start instead of far past its end.
        for (Line& line : syncedLines) {
            const qint64 shifted =
                offsetMs < 0
                        && line.timeMs
                               > std::numeric_limits<qint64>::max()
                                     + offsetMs
                    ? std::numeric_limits<qint64>::max()
                    : line.timeMs - offsetMs;
            line.timeMs = qMax<qint64>(0, shifted);
        }
        std::stable_sort(syncedLines.begin(), syncedLines.end(),
            [](const Line& a, const Line& b) {
                return a.timeMs < b.timeMs;
            });
        doc.synced = true;
        doc.lines = syncedLines;
        return doc;
    }
    // Plain text: trim blank edges, collapse blank runs to one
    // stanza break.
    while (!plainLines.isEmpty() && plainLines.first().isEmpty())
        plainLines.removeFirst();
    while (!plainLines.isEmpty() && plainLines.last().isEmpty())
        plainLines.removeLast();
    bool previousBlank = false;
    for (const QString& line : plainLines) {
        if (doc.lines.size() >= kMaxLines) break;
        if (line.isEmpty()) {
            if (previousBlank) continue;
            previousBlank = true;
        } else {
            previousBlank = false;
        }
        doc.lines.append({-1, line});
    }
    if (doc.lines.isEmpty()) return {};
    doc.synced = false;
    return doc;
}

Document fromSidecar(const QString& trackPath, QString* foundPath) {
    const QFileInfo info(trackPath);
    const QString base = info.absolutePath() + QLatin1Char('/')
                       + info.completeBaseName();
    const QStringList candidates{base + QStringLiteral(".lrc"),
                                 base + QStringLiteral(".LRC"),
                                 trackPath + QStringLiteral(".lrc")};
    for (const QString& candidate : candidates) {
        QFile file;
        if (!openRegularFile(file, candidate)) continue;
        const QByteArray bytes = file.read(kMaxTextBytes);
        Document doc = parseText(decodeTextBytes(bytes));
        if (!doc.isEmpty()) {
            if (foundPath) *foundPath = candidate;
            return doc;
        }
    }
    return {};
}

Document fromEmbedded(const QString& trackPath) {
    QFile file;
    if (!openRegularFile(file, trackPath)) return {};
    const QByteArray magic = file.read(12);
    if (magic.startsWith("ID3")) return fromId3(file);
    if (magic.startsWith("fLaC")) return fromFlac(file);
    if (magic.startsWith("OggS")) return fromOgg(file);
    if (magic.size() == 12 && magic.mid(8, 4) == "WAVE"
            && (magic.startsWith("RIFF") || magic.startsWith("RIFX")
                || magic.startsWith("RF64")))
        return fromWav(file);
    // MP4 family: first box is usually ftyp (size + "ftyp"), but a
    // moov-first file is legal too; the box walk validates sizes.
    if (magic.size() >= 8
            && (magic.mid(4, 4) == "ftyp" || magic.mid(4, 4) == "moov"
                || magic.mid(4, 4) == "free" || magic.mid(4, 4) == "skip"
                || magic.mid(4, 4) == "mdat"))
        return fromMp4(file);
    return {};
}

Document loadForTrack(const QString& trackPath, QString* source,
                      QString* sourceName) {
    QString sidecarPath;
    const Document sidecar = fromSidecar(trackPath, &sidecarPath);
    const Document embedded = fromEmbedded(trackPath);
    const Document* chosen = nullptr;
    const char* chosenSource = "";
    if (sidecar.synced) {
        chosen = &sidecar; chosenSource = "sidecar";
    } else if (embedded.synced) {
        chosen = &embedded; chosenSource = "embedded";
    } else if (!sidecar.isEmpty()) {
        chosen = &sidecar; chosenSource = "sidecar";
    } else if (!embedded.isEmpty()) {
        chosen = &embedded; chosenSource = "embedded";
    }
    if (source) *source = QString::fromLatin1(chosenSource);
    if (sourceName)
        *sourceName = QString::fromLatin1(chosenSource)
                          == QStringLiteral("sidecar")
            ? QFileInfo(sidecarPath).fileName() : QString();
    return chosen ? *chosen : Document{};
}

} // namespace Lyrics
