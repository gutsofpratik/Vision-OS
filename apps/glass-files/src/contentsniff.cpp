#include "contentsniff.h"

namespace ContentSniff {
namespace {

bool startsWith(const QByteArray& head, const char* magic,
                qsizetype len) {
    return head.size() >= len
        && head.left(len) == QByteArray(magic, len);
}
template <qsizetype N>
bool startsWith(const QByteArray& head, const char (&magic)[N]) {
    return startsWith(head, magic, N - 1);
}
bool at(const QByteArray& head, qsizetype offset, const char* magic,
        qsizetype len) {
    return head.size() >= offset + len
        && head.mid(offset, len) == QByteArray(magic, len);
}
template <qsizetype N>
bool at(const QByteArray& head, qsizetype offset,
        const char (&magic)[N]) {
    return at(head, offset, magic, N - 1);
}
Sniffed hit(const char* mime, const char* kind) {
    return {QString::fromLatin1(mime), QString::fromLatin1(kind)};
}

// Batch1118: an Ogg container is not inherently ambiguous —
// the first packet of each beginning-of-stream (BOS) page
// carries a codec identification header. Walk the BOS pages
// that fit whole in the head (they come first in a multiplexed
// group; the first non-BOS or incomplete page ends the walk)
// and claim a Kind only when every BOS stream in the head is
// a known codec of one Kind. A multiplexed audio+video file,
// an unknown codec, or a truncated/mid-stream first page
// keeps the honest application/ogg with no Kind claim. The
// Skeleton "fishead" stream is metadata, not media, so it
// neither claims nor blocks the media stream beside it.
Sniffed sniffOgg(const QByteArray& head) {
    const Sniffed fallback{QStringLiteral("application/ogg"),
                           QString()};
    Sniffed claimed;
    qsizetype at = 0;
    for (int page = 0; page < 16; ++page) {
        // Page header: "OggS", version, type, granule (8),
        // serial (4), sequence (4), CRC (4), segment count.
        if (head.size() - at < 27
                || head.mid(at, 4) != QByteArray("OggS", 4)
                || head.at(at + 4) != '\0')
            break;
        const bool bos = uchar(head.at(at + 5)) & 0x02;
        if (!bos) break;
        const int segments = uchar(head.at(at + 26));
        if (head.size() - at < 27 + segments) break;
        qsizetype payload = 0;
        qsizetype packet = 0; // first packet, if it ends here
        bool packetComplete = false;
        for (int i = 0; i < segments; ++i) {
            const int len = uchar(head.at(at + 27 + i));
            payload += len;
            if (!packetComplete) {
                packet += len;
                packetComplete = len < 255;
            }
        }
        const qsizetype bodyAt = at + 27 + segments;
        if (head.size() - bodyAt < payload || !packetComplete)
            break; // truncated page, or packet spans pages
        const QByteArray id = head.mid(bodyAt, packet);
        Sniffed stream;
        if (startsWith(id, "\x01vorbis"))
            stream = hit("audio/vorbis", "Audio");
        else if (startsWith(id, "OpusHead"))
            stream = hit("audio/opus", "Audio");
        else if (startsWith(id, "Speex   "))
            stream = hit("audio/x-speex", "Audio");
        else if (startsWith(id, "\x7f" "FLAC"))
            stream = hit("audio/flac", "Audio");
        else if (startsWith(id, "\x80theora"))
            stream = hit("video/x-theora", "Video");
        else if (startsWith(id, "fishead\0")) {
            at = bodyAt + payload;
            continue; // Skeleton metadata stream
        } else {
            return fallback; // unknown codec: no Kind claim
        }
        if (claimed.kind.isEmpty()) {
            claimed = stream;
        } else if (claimed.kind != stream.kind) {
            return fallback; // multiplexed audio+video
        } else if (claimed.mime != stream.mime) {
            claimed.mime = fallback.mime; // one Kind, many codecs
        }
        at = bodyAt + payload;
    }
    return claimed.kind.isEmpty() ? fallback : claimed;
}

} // namespace

bool isGenericKind(const QString& kind) {
    return kind == QStringLiteral("File")
        || kind.endsWith(QStringLiteral(" File"));
}

Sniffed sniff(const QByteArray& head) {
    if (head.isEmpty()) return {};
    // Images.
    if (startsWith(head, "\x89PNG\r\n\x1a\n"))
        return hit("image/png", "Image");
    if (startsWith(head, "\xff\xd8\xff"))
        return hit("image/jpeg", "Image");
    if (startsWith(head, "GIF87a") || startsWith(head, "GIF89a"))
        return hit("image/gif", "Image");
    if (startsWith(head, "RIFF") && at(head, 8, "WEBP"))
        return hit("image/webp", "Image");
    if (startsWith(head, "BM") && head.size() >= 14
        && head.mid(6, 4) == QByteArray(4, '\0'))
        return hit("image/bmp", "Image");
    if (startsWith(head, "II*\0") || startsWith(head, "MM\0*"))
        return hit("image/tiff", "Image");
    if (startsWith(head, "\0\0\x01\0") && head.size() >= 6)
        return hit("image/x-icon", "Image");
    // ISO-BMFF family: "ftyp" at offset 4, brand decides.
    if (at(head, 4, "ftyp") && head.size() >= 12) {
        const QByteArray brand = head.mid(8, 4);
        if (brand == "avif" || brand == "avis")
            return hit("image/avif", "Image");
        if (brand == "heic" || brand == "heix" || brand == "hevc"
            || brand == "mif1" || brand == "msf1")
            return hit("image/heic", "Image");
        if (brand == "qt  ")
            return hit("video/quicktime", "Video");
        if (brand.startsWith("mp4") || brand == "isom"
            || brand == "iso2" || brand == "avc1"
            || brand.startsWith("M4V"))
            return hit("video/mp4", "Video");
        if (brand.startsWith("M4A") || brand.startsWith("M4B"))
            return hit("audio/mp4", "Audio");
        return {}; // an ftyp we cannot name honestly
    }
    if (startsWith(head, "%PDF-"))
        return hit("application/pdf", "PDF Document");
    // Archives / compressed streams.
    if (startsWith(head, "PK\x03\x04")
        || startsWith(head, "PK\x05\x06")
        || startsWith(head, "PK\x07\x08"))
        return hit("application/zip", "Archive");
    if (startsWith(head, "7z\xbc\xaf\x27\x1c"))
        return hit("application/x-7z-compressed", "Archive");
    if (startsWith(head, "Rar!\x1a\x07"))
        return hit("application/vnd.rar", "Archive");
    if (startsWith(head, "\x1f\x8b"))
        return hit("application/gzip", "Archive");
    if (startsWith(head, "\xfd" "7zXZ\0"))
        return hit("application/x-xz", "Archive");
    if (startsWith(head, "BZh") && head.size() >= 4
        && head.at(3) >= '1' && head.at(3) <= '9')
        return hit("application/x-bzip2", "Archive");
    if (startsWith(head, "\x28\xb5\x2f\xfd"))
        return hit("application/zstd", "Archive");
    if (startsWith(head, "\x04\x22\x4d\x18"))
        return hit("application/x-lz4", "Archive");
    // ustar magic sits at offset 257 in a tar header block.
    if (at(head, 257, "ustar"))
        return hit("application/x-tar", "Archive");
    // Audio.
    // Frame sync alone is not enough: require the whole 4-byte
    // header and reject its forbidden/reserved values (version
    // 01, layer 00, bitrate 1111, sampling 11, emphasis 11), or
    // any binary starting FF FB is invented as Audio. Bitrate
    // 0000 (free format) stays valid.
    if (startsWith(head, "ID3")
        || (head.size() >= 4
            && uchar(head.at(0)) == 0xff
            && (uchar(head.at(1)) & 0xe0) == 0xe0
            && ((uchar(head.at(1)) >> 3) & 0x3) != 0x1
            && ((uchar(head.at(1)) >> 1) & 0x3) != 0x0
            && (uchar(head.at(2)) >> 4) != 0xf
            && ((uchar(head.at(2)) >> 2) & 0x3) != 0x3
            && (uchar(head.at(3)) & 0x3) != 0x3))
        return hit("audio/mpeg", "Audio");
    if (startsWith(head, "fLaC"))
        return hit("audio/flac", "Audio");
    if (startsWith(head, "RIFF") && at(head, 8, "WAVE"))
        return hit("audio/x-wav", "Audio");
    if (startsWith(head, "OggS"))
        return sniffOgg(head);
    // Video: EBML header, DocType string names the flavour.
    if (startsWith(head, "\x1a\x45\xdf\xa3")) {
        if (head.left(64).contains("webm"))
            return hit("video/webm", "Video");
        if (head.left(64).contains("matroska"))
            return hit("video/x-matroska", "Video");
        return {QStringLiteral("video/x-matroska"),
                QStringLiteral("Video")};
    }
    // Fonts.
    if (startsWith(head, "\0\x01\0\0") || startsWith(head, "true"))
        return hit("font/ttf", "Font");
    if (startsWith(head, "OTTO"))
        return hit("font/otf", "Font");
    if (startsWith(head, "wOFF"))
        return hit("font/woff", "Font");
    if (startsWith(head, "wOF2"))
        return hit("font/woff2", "Font");
    if (startsWith(head, "ttcf"))
        return hit("font/collection", "Font");
    if (startsWith(head, "SQLite format 3\0"))
        return hit("application/vnd.sqlite3", "Database");
    // Programs. ELF and Mach-O only: "MZ" alone is two common
    // letters, and 0xcafebabe is also a Java class file.
    if (startsWith(head, "\x7f" "ELF"))
        return hit("application/x-executable", "Application");
    if (startsWith(head, "\xfe\xed\xfa\xce")
        || startsWith(head, "\xce\xfa\xed\xfe")
        || startsWith(head, "\xfe\xed\xfa\xcf")
        || startsWith(head, "\xcf\xfa\xed\xfe"))
        return hit("application/x-mach-binary", "Application");
    // A shebang is a script whatever the name says. Require a
    // plausible interpreter path so "#!" in prose stays unknown.
    if (startsWith(head, "#!")) {
        const qsizetype eol = head.indexOf('\n');
        const QByteArray line =
            head.left(eol < 0 ? head.size() : eol);
        if (line.contains("/bin/") || line.contains("/env "))
            return hit("text/x-script", "Code");
    }
    return {};
}

} // namespace ContentSniff
