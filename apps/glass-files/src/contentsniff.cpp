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
        // Audio or video inside — mime only, no Kind claim.
        return {QStringLiteral("application/ogg"), QString()};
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
