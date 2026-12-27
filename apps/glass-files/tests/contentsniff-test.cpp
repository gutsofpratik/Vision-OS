// Harness for content identification (src/contentsniff.*) and
// its Kind wiring rule: only generic Kinds are sniffed in
// listings, known extensions keep their Kind there.
#include "contentsniff.h"
#include "filekind.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(const QByteArray& head, const char* mime,
                   const char* kind, const char* what) {
    ++checks;
    const ContentSniff::Sniffed got = ContentSniff::sniff(head);
    if (got.mime != QString::fromLatin1(mime)
            || got.kind != QString::fromLatin1(kind)) {
        ++failures;
        std::printf("FAIL %s: got %s/%s want %s/%s\n", what,
                    qPrintable(got.mime), qPrintable(got.kind),
                    mime, kind);
    }
}
static void expectGeneric(const char* name, const char* suffix,
                          bool want) {
    ++checks;
    const QString kind = FileKind::kindFor(
        QString::fromLatin1(name), QString::fromLatin1(suffix),
        false);
    if (ContentSniff::isGenericKind(kind) != want) {
        ++failures;
        std::printf("FAIL generic %s: kind %s want %d\n", name,
                    qPrintable(kind), int(want));
    }
}

// One Ogg page carrying a single complete packet (payload < 255
// bytes): capture pattern, version 0, header type, granule,
// serial, sequence, CRC (unchecked by the sniffer), segment
// table, payload.
static QByteArray oggPage(const QByteArray& payload, bool bos,
                          quint32 serial) {
    QByteArray page("OggS", 4);
    page += char(0);                       // version
    page += char(bos ? 0x02 : 0x00);       // header type
    page += QByteArray(8, '\0');           // granule position
    for (int i = 0; i < 4; ++i)
        page += char((serial >> (8 * i)) & 0xff);
    page += QByteArray(4, '\0');           // sequence number
    page += QByteArray(4, '\0');           // CRC
    page += char(1);                       // one segment
    page += char(payload.size());
    page += payload;
    return page;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    expect(QByteArray("\x89PNG\r\n\x1a\n....", 12),
           "image/png", "Image", "png");
    expect(QByteArray("\xff\xd8\xff\xe0", 4),
           "image/jpeg", "Image", "jpeg");
    expect("GIF89a..", "image/gif", "Image", "gif");
    expect(QByteArray("RIFF\x24\0\0\0WEBP", 12),
           "image/webp", "Image", "webp");
    expect(QByteArray("RIFF\x24\0\0\0WAVE", 12),
           "audio/x-wav", "Audio", "wav");
    expect("%PDF-1.7\n", "application/pdf", "PDF Document", "pdf");
    expect(QByteArray("PK\x03\x04....", 8),
           "application/zip", "Archive", "zip");
    expect(QByteArray("PK\x05\x06", 4),
           "application/zip", "Archive", "empty zip");
    expect(QByteArray("7z\xbc\xaf\x27\x1c", 6),
           "application/x-7z-compressed", "Archive", "7z");
    expect(QByteArray("\x1f\x8b\x08", 3),
           "application/gzip", "Archive", "gzip");
    expect(QByteArray("\xfd" "7zXZ\0", 6),
           "application/x-xz", "Archive", "xz");
    expect("BZh9", "application/x-bzip2", "Archive", "bzip2");
    expect("BZh0", "", "", "bzip2 bad level digit");
    expect(QByteArray("\x28\xb5\x2f\xfd", 4),
           "application/zstd", "Archive", "zstd");
    expect(QByteArray(257, '\0') + "ustar\0",
           "application/x-tar", "Archive", "tar ustar");
    expect("ID3\x04\0", "audio/mpeg", "Audio", "mp3 id3");
    expect(QByteArray("\xff\xfb\x90\0", 4),
           "audio/mpeg", "Audio", "mp3 frame sync");
    expect(QByteArray("\xff\xf1\x50\0", 4), "", "",
           "adts aac is not mp3");
    // A bare sync is not a frame: the whole 4-byte MPEG audio
    // header must be present and its forbidden/reserved field
    // values (bitrate 1111, sampling 11, emphasis 11) rejected,
    // or any binary starting FF FB is invented as Audio.
    expect(QByteArray("\xff\xfb", 2), "", "",
           "truncated mp3 frame header");
    expect(QByteArray("\xff\xfb\xf0\0", 4), "", "",
           "mp3 forbidden bitrate index");
    expect(QByteArray("\xff\xfb\x9c\0", 4), "", "",
           "mp3 reserved sampling index");
    expect(QByteArray("\xff\xfb\x90\x03", 4), "", "",
           "mp3 reserved emphasis");
    expect(QByteArray("\xff\xfb\0\0", 4),
           "audio/mpeg", "Audio", "mp3 free-format bitrate");
    expect(QByteArray("\xff\xf3\x90\0", 4),
           "audio/mpeg", "Audio", "mpeg2 layer iii frame");
    expect("fLaC....", "audio/flac", "Audio", "flac");
    expect("OggS....", "application/ogg", "",
           "ogg: mime only, no kind claim");
    // Batch1118: the first packet of a beginning-of-stream Ogg
    // page names its codec, so an extensionless Ogg audio/video
    // file is not a generic "BIN File" when the bytes in the
    // 512-byte head already prove the Kind. Multiplexed or
    // unknown streams keep the honest mime-only answer.
    expect(oggPage(QByteArray("\x01vorbis", 7) + QByteArray(23, '\0'),
                   true, 1),
           "audio/vorbis", "Audio", "ogg vorbis bos");
    expect(oggPage(QByteArray("OpusHead", 8) + QByteArray(11, '\0'),
                   true, 1),
           "audio/opus", "Audio", "ogg opus bos");
    expect(oggPage(QByteArray("Speex   ", 8) + QByteArray(72, '\0'),
                   true, 1),
           "audio/x-speex", "Audio", "ogg speex bos");
    expect(oggPage(QByteArray("\x7f" "FLAC", 5) + QByteArray(8, '\0'),
                   true, 1),
           "audio/flac", "Audio", "ogg flac bos");
    expect(oggPage(QByteArray("\x80theora", 7) + QByteArray(35, '\0'),
                   true, 1),
           "video/x-theora", "Video", "ogg theora bos");
    expect(oggPage(QByteArray("\x01vorbis", 7) + QByteArray(23, '\0'),
                   true, 1)
               + oggPage(QByteArray("\x80theora", 7)
                             + QByteArray(35, '\0'),
                         true, 2),
           "application/ogg", "", "ogg multiplexed audio+video");
    expect(oggPage(QByteArray("fishead\0", 8) + QByteArray(56, '\0'),
                   true, 1)
               + oggPage(QByteArray("\x80theora", 7)
                             + QByteArray(35, '\0'),
                         true, 2),
           "video/x-theora", "Video", "ogg skeleton+theora");
    expect(oggPage(QByteArray("\x01unknowncodec", 14), true, 1),
           "application/ogg", "", "ogg unknown codec bos");
    expect(oggPage(QByteArray("\x01vorbis", 7) + QByteArray(23, '\0'),
                   false, 1),
           "application/ogg", "", "ogg non-bos first page");
    expect(oggPage(QByteArray("\x01vorbis", 7) + QByteArray(23, '\0'),
                   true, 1)
               .left(40),
           "application/ogg", "", "ogg truncated bos page");
    expect(QByteArray("\0\0\0\x18" "ftypisom", 12),
           "video/mp4", "Video", "mp4 ftyp");
    expect(QByteArray("\0\0\0\x18" "ftypqt  ", 12),
           "video/quicktime", "Video", "mov ftyp");
    expect(QByteArray("\0\0\0\x18" "ftypavif", 12),
           "image/avif", "Image", "avif ftyp");
    expect(QByteArray("\0\0\0\x18" "ftypheic", 12),
           "image/heic", "Image", "heic ftyp");
    expect(QByteArray("\0\0\0\x18" "ftypzzzz", 12), "", "",
           "unknown ftyp brand stays unknown");
    expect(QByteArray("\x1a\x45\xdf\xa3", 4)
               + QByteArray(20, '\0') + "webm",
           "video/webm", "Video", "webm doctype");
    expect(QByteArray("\x1a\x45\xdf\xa3", 4)
               + QByteArray(20, '\0') + "matroska",
           "video/x-matroska", "Video", "matroska doctype");
    expect(QByteArray("\0\x01\0\0", 4), "font/ttf", "Font", "ttf");
    expect("OTTO....", "font/otf", "Font", "otf");
    expect("wOF2....", "font/woff2", "Font", "woff2");
    expect(QByteArray("SQLite format 3\0", 16),
           "application/vnd.sqlite3", "Database", "sqlite");
    expect(QByteArray("\x7f" "ELF\x02", 5),
           "application/x-executable", "Application", "elf");
    expect("#!/bin/sh\necho hi\n", "text/x-script", "Code",
           "shebang");
    expect("#!/usr/bin/env python3\n", "text/x-script", "Code",
           "env shebang");
    expect("#! just a note\n", "", "", "prose hash-bang");
    expect("plain text, no signature\n", "", "", "text unknown");
    expect("", "", "", "empty");
    expect(QByteArray("\x89PN", 3), "", "", "truncated png");
    expect(QByteArray("BM", 2), "", "", "truncated bmp");
    expect(QByteArray("BM\0\0\0\0\0\0\0\0\0\0\0\0", 14),
           "image/bmp", "Image", "bmp");
    expect("BM this is a sentence, not a bitmap", "", "",
           "BM prose is not bmp");
    // Listing rule: sniff only when the name says nothing.
    expectGeneric("photo", "", true);
    expectGeneric("download.bin", "bin", true);
    expectGeneric("photo.txt", "txt", false);
    expectGeneric("photo.png", "png", false);
    expectGeneric("Makefile", "", false);
    expectGeneric("LICENSE", "", false);
    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
