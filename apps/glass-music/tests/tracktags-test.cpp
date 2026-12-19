// Standalone harness for src/tracktags.cpp: ID3v2.2/2.3/2.4
// TIT2/TPE1/TPE2/TALB/TCON/TCOM (encodings, numeric refs,
// refinements, multi-value, unsynchronisation, big cover-art frame
// skipped), ID3v1 trailer gap-fill, FLAC Vorbis comments (repeated
// entries), MP4 ©nam/©ART/aART/©alb/©gen/gnre/©wrt (precedence,
// moov after mdat), Ogg Vorbis/Opus/Speex/FLAC-in-Ogg comments
// (multi-page packets),
// WAV id3/INFO/RF64, resolveDisplay per-field filename/folder
// fallback (partial/empty/corrupt tags), dedupe/casing, and
// corrupt/truncated fixtures. Temp dir only; no real library touched.
#include "tracktags.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void expect(const QString& what, const QString& got,
                   const QString& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got [%s] want [%s]\n", qPrintable(what),
                    qPrintable(got), qPrintable(want));
    }
}
static void expectTags(const QString& what, const TrackTags::Tags& got,
                       const QString& genres, const QString& composers) {
    expect(what + " genres", got.genres.join(QStringLiteral("|")), genres);
    expect(what + " composers",
           got.composers.join(QStringLiteral("|")), composers);
}
// Library-row identity: tagged fields win, absent ones keep the
// filename/folder fallback passed here, field by field.
static void expectIdentity(const QString& what,
                           const TrackTags::Tags& got,
                           const QString& title, const QString& artist,
                           const QString& album) {
    const TrackTags::Display d = TrackTags::resolveDisplay(
        got, QStringLiteral("Fallback Title"),
        QStringLiteral("Fallback Artist"),
        QStringLiteral("Fallback Album"));
    expect(what + " title", d.title, title);
    expect(what + " artist", d.artist, artist);
    expect(what + " album", d.album, album);
}

static QString writeFile(const QDir& dir, const QString& name,
                         const QByteArray& bytes) {
    const QString path = dir.filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size())
        std::printf("FAIL fixture write %s\n", qPrintable(name));
    return path;
}

// ---- fixture builders --------------------------------------------------
static QByteArray syncsafe(quint32 v) {
    QByteArray b;
    for (int shift = 21; shift >= 0; shift -= 7)
        b += char((v >> shift) & 0x7F);
    return b;
}
static QByteArray be32(quint32 v) {
    QByteArray b;
    for (int shift = 24; shift >= 0; shift -= 8)
        b += char((v >> shift) & 0xFF);
    return b;
}
static QByteArray le32(quint32 v) {
    QByteArray b;
    for (int shift = 0; shift < 32; shift += 8)
        b += char((v >> shift) & 0xFF);
    return b;
}
static QByteArray utf16(const QString& s, bool bigEndian, bool bom) {
    QByteArray b;
    if (bom) b += bigEndian ? QByteArray("\xFE\xFF", 2)
                            : QByteArray("\xFF\xFE", 2);
    for (QChar c : s) {
        const quint16 u = c.unicode();
        if (bigEndian) { b += char(u >> 8); b += char(u & 0xFF); }
        else { b += char(u & 0xFF); b += char(u >> 8); }
    }
    return b;
}
// ID3v2.3/v2.4 frame (v2.4 size is syncsafe).
static QByteArray frame(const QByteArray& id, const QByteArray& body,
                        int major, quint8 flagByte2 = 0) {
    QByteArray b = id;
    b += major == 4 ? syncsafe(quint32(body.size()))
                    : be32(quint32(body.size()));
    b += char(0); b += char(flagByte2);
    b += body;
    return b;
}
static QByteArray textFrame(const QByteArray& id, const QString& value,
                            int major) {
    return frame(id, QByteArray(1, char(3)) + value.toUtf8(), major);
}
static QByteArray id3Tag(const QByteArray& frames, int major,
                         quint8 flags = 0) {
    QByteArray b = "ID3";
    b += char(major); b += char(0); b += char(flags);
    b += syncsafe(quint32(frames.size()));
    b += frames;
    return b;
}
static QByteArray box(const QByteArray& type, const QByteArray& body) {
    return be32(quint32(body.size() + 8)) + type + body;
}
static QByteArray dataBox(const QByteArray& value, quint32 dataType = 1) {
    return box("data", be32(dataType) + be32(0) + value);
}

// Vorbis comment body (vendor + counted KEY=value), as in FLAC/Ogg.
static QByteArray vorbisBody(const QList<QByteArray>& comments) {
    QByteArray b;
    b += le32(6); b += "vendor";
    b += le32(quint32(comments.size()));
    for (const QByteArray& c : comments) {
        b += le32(quint32(c.size()));
        b += c;
    }
    return b;
}
// One Ogg page carrying the given segment sizes of payload.
static QByteArray oggPage(quint32 serial, quint32 seq, quint8 flags,
                          const QList<int>& segments,
                          const QByteArray& payload) {
    QByteArray b = "OggS";
    b += char(0); b += char(flags);
    b += QByteArray(8, '\0'); // granule
    b += le32(serial); b += le32(seq); b += le32(0); // CRC unchecked
    b += char(segments.size());
    for (int s : segments) b += char(s);
    b += payload;
    return b;
}
// Pages for one packet, at most maxSegments segments per page, so a
// long comment packet genuinely spans pages (continued flag set).
static QByteArray oggPacketPages(quint32 serial, quint32& seq,
                                 const QByteArray& packet,
                                 int maxSegments = 255) {
    QList<int> segments;
    int left = packet.size();
    while (left >= 255) { segments += 255; left -= 255; }
    segments += left; // final segment (< 255, may be 0)
    QByteArray out;
    int at = 0;
    for (int i = 0; i < segments.size(); i += maxSegments) {
        const QList<int> pageSegs = segments.mid(i, maxSegments);
        int bytes = 0;
        for (int s : pageSegs) bytes += s;
        out += oggPage(serial, seq++, i == 0 ? 0 : 0x01, pageSegs,
                       packet.mid(at, bytes));
        at += bytes;
    }
    return out;
}
static QByteArray oggVorbis(const QList<QByteArray>& comments,
                            bool spanPages = false) {
    quint32 seq = 0;
    QByteArray id = QByteArray("\x01vorbis", 7) + QByteArray(23, '\0');
    QByteArray comment = QByteArray("\x03vorbis", 7)
        + vorbisBody(comments) + char(1); // framing bit
    QByteArray setup = QByteArray("\x05vorbis", 7) + "setup";
    return oggPacketPages(42, seq, id)
        + oggPacketPages(42, seq, comment, spanPages ? 1 : 255)
        + oggPacketPages(42, seq, setup);
}
static QByteArray oggOpus(const QList<QByteArray>& comments) {
    quint32 seq = 0;
    QByteArray head = QByteArray("OpusHead") + QByteArray(11, '\0');
    QByteArray tags = QByteArray("OpusTags") + vorbisBody(comments);
    return oggPacketPages(7, seq, head)
        + oggPacketPages(7, seq, tags, 1)
        + oggPacketPages(7, seq, QByteArray("audio-packet"));
}

static QByteArray flacBlock(quint8 type, const QByteArray& body,
                            bool last = false) {
    QByteArray b;
    b += char((last ? 0x80 : 0) | type);
    b += char((body.size() >> 16) & 0xFF);
    b += char((body.size() >> 8) & 0xFF);
    b += char(body.size() & 0xFF);
    return b + body;
}
// FLAC-in-Ogg: id packet carries STREAMINFO, later header packets
// carry one metadata block each (padding, then the comment).
static QByteArray oggFlac(const QList<QByteArray>& comments,
                          int declaredHeaders = 3) {
    quint32 seq = 0;
    QByteArray id = QByteArray("\x7f""FLAC", 5);
    id += char(1); id += char(0); // version 1.0
    id += char((declaredHeaders >> 8) & 0xFF);
    id += char(declaredHeaders & 0xFF);
    id += "fLaC" + flacBlock(0, QByteArray(34, '\0'));
    return oggPacketPages(9, seq, id)
        + oggPacketPages(9, seq, flacBlock(1, QByteArray(300, '\0')))
        + oggPacketPages(9, seq,
                         flacBlock(4, vorbisBody(comments), true), 1)
        + oggPacketPages(9, seq, QByteArray("audio-packet"));
}
static QByteArray oggSpeex(const QList<QByteArray>& comments) {
    quint32 seq = 0;
    QByteArray head = QByteArray("Speex   ") + QByteArray(72, '\0');
    return oggPacketPages(11, seq, head)
        + oggPacketPages(11, seq, vorbisBody(comments), 1)
        + oggPacketPages(11, seq, QByteArray("audio-packet"));
}
// WAV chunk (pad byte for odd sizes), RIFF/RIFX/RF64 wrapper, INFO list.
static QByteArray wavChunk(const QByteArray& type,
                           const QByteArray& body, bool be = false) {
    QByteArray b = type;
    b += be ? be32(quint32(body.size())) : le32(quint32(body.size()));
    b += body;
    if (body.size() & 1) b += char(0);
    return b;
}
static QByteArray wavFile(const QByteArray& chunks,
                          const QByteArray& form = "RIFF") {
    QByteArray b = form;
    b += le32(quint32(4 + chunks.size()));
    b += "WAVE";
    b += chunks;
    return b;
}
static QByteArray wavInfo(
        const QList<QPair<QByteArray, QByteArray>>& entries,
        bool be = false) {
    QByteArray body = "INFO";
    for (const auto& e : entries)
        body += wavChunk(e.first, e.second + char(0), be);
    return wavChunk("LIST", body, be);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QDir dir(tmp.path());

    // ---- genre value parsing (pure) ------------------------------------
    expect("ref 17", TrackTags::parseGenreValue("(17)").join("|"), "Rock");
    expect("refinement",
           TrackTags::parseGenreValue("(17)Alternative Rock").join("|"),
           "Alternative Rock");
    expect("two refs", TrackTags::parseGenreValue("(17)(8)").join("|"),
           "Rock|Jazz");
    expect("RX", TrackTags::parseGenreValue("(RX)").join("|"), "Remix");
    expect("CR", TrackTags::parseGenreValue("(CR)").join("|"), "Cover");
    expect("bare number", TrackTags::parseGenreValue("13").join("|"), "Pop");
    expect("plain", TrackTags::parseGenreValue("Shoegaze").join("|"),
           "Shoegaze");
    expect("paren name kept",
           TrackTags::parseGenreValue("(Live)").join("|"), "(Live)");
    expect("escaped paren",
           TrackTags::parseGenreValue("((17)").join("|"), "(17)");
    expect("out of range ref kept verbatim-ish",
           TrackTags::parseGenreValue("(999)").join("|"), "");
    expect("empty", TrackTags::parseGenreValue("  ").join("|"), "");
    expect("genre id 0", TrackTags::genreNameForId(0), "Blues");
    expect("genre id 147", TrackTags::genreNameForId(147), "Synthpop");
    expect("genre id 148", TrackTags::genreNameForId(148), "");
    expect("genre id -1", TrackTags::genreNameForId(-1), "");

    // ---- ID3v2.3: numeric genre + UTF-16 composer -----------------------
    {
        QByteArray frames = textFrame("TCON", "(17)", 3);
        frames += frame("TCOM",
                        QByteArray(1, char(1))
                            + utf16("Ludwig van Beethoven", false, true),
                        3);
        const QString p = writeFile(dir, "v23.mp3",
                                    id3Tag(frames, 3) + "audio");
        expectTags("id3v2.3", TrackTags::fromEmbedded(p), "Rock",
                   "Ludwig van Beethoven");
    }
    // ID3v2.4: NUL-separated multiple values, dedupe case-insensitively.
    {
        QByteArray genre = QByteArray(1, char(3))
            + QByteArray("Jazz\0jazz\0Fusion", 16);
        QByteArray composer = QByteArray(1, char(3))
            + QByteArray("Miles Davis\0Bill Evans", 22);
        const QString p = writeFile(
            dir, "v24.mp3",
            id3Tag(frame("TCON", genre, 4) + frame("TCOM", composer, 4),
                   4)
                + "audio");
        expectTags("id3v2.4 multi", TrackTags::fromEmbedded(p),
                   "Jazz|Fusion", "Miles Davis|Bill Evans");
    }
    // ID3v2.2 short frame ids, Latin-1.
    {
        QByteArray frames;
        const QByteArray g = QByteArray(1, char(0)) + "Classical";
        frames += QByteArray("TCO")
            + QByteArray(1, char(0)) + QByteArray(1, char(0))
            + char(g.size()) + g;
        const QByteArray c = QByteArray(1, char(0)) + "J. S. Bach";
        frames += QByteArray("TCM")
            + QByteArray(1, char(0)) + QByteArray(1, char(0))
            + char(c.size()) + c;
        const QString p = writeFile(dir, "v22.mp3",
                                    id3Tag(frames, 2) + "audio");
        expectTags("id3v2.2", TrackTags::fromEmbedded(p), "Classical",
                   "J. S. Bach");
    }
    // Big cover-art frame before TCON: skipped by seeking, not read.
    {
        QByteArray frames = frame("APIC", QByteArray(2 * 1024 * 1024, 'x'),
                                  3);
        frames += textFrame("TCON", "Ambient", 3);
        const QString p = writeFile(dir, "bigart.mp3",
                                    id3Tag(frames, 3) + "audio");
        expectTags("big APIC skipped", TrackTags::fromEmbedded(p),
                   "Ambient", "");
    }
    // Unsynchronisation: stuffed zero after FF inside the tag.
    {
        QByteArray frames = textFrame("TCON", "Rock", 3);
        // A frame whose body contains FF 00 (stuffed) before TCON.
        QByteArray stuffed = frame("PRIV",
                                   QByteArray("\xFF\x00\xFF\x00", 4), 3);
        QByteArray raw = stuffed + frames;
        // Stuffing is already in the bytes; header flag says so. The
        // parser de-stuffs, so frame sizes must describe de-stuffed
        // bodies: PRIV body de-stuffs to FF FF (2 bytes) — rebuild it
        // with that size, keeping the stuffed bytes on disk.
        QByteArray privHead = QByteArray("PRIV") + be32(2)
            + QByteArray(2, '\0');
        raw = privHead + QByteArray("\xFF\x00\xFF\x00", 4) + frames;
        const QString p = writeFile(dir, "unsync.mp3",
                                    id3Tag(raw, 3, 0x80) + "audio");
        expectTags("unsync tag", TrackTags::fromEmbedded(p), "Rock", "");
    }
    // Compressed frame is unreadable, not misread; later frame still read.
    {
        QByteArray frames = frame("TCON",
                                  QByteArray(1, char(3)) + "Garbage", 3,
                                  0x80);
        frames += textFrame("TCOM", "Real Composer", 3);
        const QString p = writeFile(dir, "compressed.mp3",
                                    id3Tag(frames, 3) + "audio");
        expectTags("compressed skipped", TrackTags::fromEmbedded(p), "",
                   "Real Composer");
    }
    // Truncated / corrupt ID3: no values, no crash.
    {
        const QString p = writeFile(dir, "trunc.mp3",
                                    QByteArray("ID3\x03\x00\x00", 6));
        expectTags("truncated id3", TrackTags::fromEmbedded(p), "", "");
        QByteArray bad = id3Tag(textFrame("TCON", "Rock", 3), 3);
        bad[6] = char(0xFF); // non-syncsafe size
        const QString p2 = writeFile(dir, "badsync.mp3", bad + "audio");
        expectTags("non-syncsafe", TrackTags::fromEmbedded(p2), "", "");
    }
    // ID3v1 trailer only: title/artist/album (space-padded) + genre
    // byte, and 255 = no genre.
    {
        QByteArray audio(500, 'a');
        QByteArray trailer(128, ' ');
        trailer.replace(0, 3, "TAG");
        trailer.replace(3, 13, "Blue in Green");
        trailer.replace(33, 11, "Miles Davis");
        trailer.replace(63, 12, "Kind of Blue");
        trailer[127] = char(8); // Jazz
        const QString p = writeFile(dir, "v1.mp3", audio + trailer);
        const TrackTags::Tags v1 = TrackTags::fromEmbedded(p);
        expectTags("id3v1 genre", v1, "Jazz", "");
        expectIdentity("id3v1", v1, "Blue in Green", "Miles Davis",
                       "Kind of Blue");
        trailer[127] = char(255);
        const QString p2 = writeFile(dir, "v1none.mp3", audio + trailer);
        expectTags("id3v1 none", TrackTags::fromEmbedded(p2), "", "");
    }
    // ID3v2 wins its own fields; the ID3v1 trailer fills the rest.
    {
        QByteArray trailer(128, '\0');
        trailer.replace(0, 3, "TAG");
        trailer.replace(3, 8, "V1 Title");
        trailer.replace(33, 9, "V1 Artist");
        trailer.replace(63, 8, "V1 Album");
        trailer[127] = char(8);
        const QString p = writeFile(
            dir, "both.mp3",
            id3Tag(textFrame("TCON", "Metal", 3)
                       + textFrame("TIT2", "V2 Title", 3), 3)
                + "audio" + trailer);
        const TrackTags::Tags both = TrackTags::fromEmbedded(p);
        expectTags("v2 beats v1", both, "Metal", "");
        expectIdentity("v2 title, v1 rest", both, "V2 Title",
                       "V1 Artist", "V1 Album");
    }

    // ---- FLAC Vorbis comments -------------------------------------------
    {
        auto entry = [](const QByteArray& s) {
            return le32(quint32(s.size())) + s;
        };
        QByteArray comment = le32(6) + "vendor" + le32(9);
        comment += entry("GENRE=Electronic");
        comment += entry("genre=IDM");       // keys case-insensitive
        comment += entry("COMPOSER=Aphex Twin");
        comment += entry("TITLE=Windowlicker");
        comment += entry("ARTIST=Aphex Twin");
        comment += entry("artist=aphex twin"); // deduped
        comment += entry("ALBUM=Windowlicker EP");
        comment += entry("ALBUMARTIST=Not The Artist");
        comment += entry("COMPOSER=Aphex Twin"); // deduped
        QByteArray flac = "fLaC";
        // STREAMINFO block (type 0, 34 bytes), not last.
        flac += char(0x00) + QByteArray("\x00\x00\x22", 3)
            + QByteArray(34, '\0');
        // Vorbis comment block (type 4), last.
        flac += char(0x84)
            + QByteArray(1, char((comment.size() >> 16) & 0xFF))
            + QByteArray(1, char((comment.size() >> 8) & 0xFF))
            + QByteArray(1, char(comment.size() & 0xFF))
            + comment + "audio";
        const QString p = writeFile(dir, "song.flac", flac);
        const TrackTags::Tags flacTags = TrackTags::fromEmbedded(p);
        expectTags("flac", flacTags, "Electronic|IDM", "Aphex Twin");
        // ARTIST wins over ALBUMARTIST at display time.
        expectIdentity("flac", flacTags, "Windowlicker", "Aphex Twin",
                       "Windowlicker EP");
    }

    // ---- MP4 ©gen / ©wrt, moov after mdat --------------------------------
    {
        QByteArray ilst = box(QByteArray("\xA9nam", 4),
                              dataBox("Time: The Donut of the Heart"))
            + box("aART", dataBox("Album Artist Only"))
            + box(QByteArray("\xA9" "ART", 4), dataBox("J Dilla"))
            + box(QByteArray("\xA9" "alb", 4), dataBox("Donuts"))
            + box(QByteArray("\xA9gen", 4),
                              dataBox("Hip-Hop"))
            + box(QByteArray("\xA9wrt", 4),
                  dataBox(utf16("J Dilla", true, false), 2));
        QByteArray moov = box("moov", box("udta",
            box("meta", QByteArray(4, '\0') + box("ilst", ilst))));
        QByteArray mp4 = box("ftyp", "M4A \x00\x00\x00\x00")
            + box("mdat", QByteArray(1000, 'a')) + moov;
        const QString p = writeFile(dir, "song.m4a", mp4);
        const TrackTags::Tags mp4Tags = TrackTags::fromEmbedded(p);
        expectTags("mp4 text", mp4Tags, "Hip-Hop", "J Dilla");
        // ©ART wins over aART even though aART came first.
        expectIdentity("mp4", mp4Tags, "Time: The Donut of the Heart",
                       "J Dilla", "Donuts");
    }
    // MP4 gnre index (ID3v1 + 1), and ©gen precedence over gnre.
    {
        QByteArray gnreVal;
        gnreVal += char(0); gnreVal += char(18); // 17 + 1 = Rock
        QByteArray ilst = box("gnre", dataBox(gnreVal, 0));
        QByteArray mp4 = box("ftyp", "M4A \x00\x00\x00\x00")
            + box("moov", box("udta", box("meta",
                QByteArray(4, '\0') + box("ilst", ilst))));
        const QString p = writeFile(dir, "gnre.m4a", mp4);
        expectTags("mp4 gnre", TrackTags::fromEmbedded(p), "Rock", "");

        ilst += box(QByteArray("\xA9gen", 4), dataBox("Shoegaze"));
        mp4 = box("ftyp", "M4A \x00\x00\x00\x00")
            + box("moov", box("udta", box("meta",
                QByteArray(4, '\0') + box("ilst", ilst))));
        const QString p2 = writeFile(dir, "both.m4a", mp4);
        expectTags("mp4 gen beats gnre", TrackTags::fromEmbedded(p2),
                   "Shoegaze", "");
    }
    // Corrupt MP4 box size: nothing invented.
    {
        QByteArray mp4 = box("ftyp", "M4A \x00\x00\x00\x00")
            + be32(0xFFFFFFF0) + "moov" + "junk";
        const QString p = writeFile(dir, "corrupt.m4a", mp4);
        expectTags("corrupt mp4", TrackTags::fromEmbedded(p), "", "");
    }

    // ---- untagged / unknown ----------------------------------------------
    {
        const QString p = writeFile(dir, "plain.ogg",
                                    QByteArray("OggS....audio"));
        expectTags("corrupt ogg header", TrackTags::fromEmbedded(p), "", "");
        expectTags("missing file",
                   TrackTags::fromEmbedded(dir.filePath("nope.mp3")),
                   "", "");
        const QString p2 = writeFile(dir, "empty.mp3", QByteArray());
        expectTags("empty file", TrackTags::fromEmbedded(p2), "", "");
    }
    // Whitespace/newlines in a value collapse; overlong values cap.
    {
        const QString p = writeFile(
            dir, "messy.mp3",
            id3Tag(textFrame("TCOM", "  A\n  B\t C  ", 3), 3) + "audio");
        expectTags("whitespace collapse", TrackTags::fromEmbedded(p), "",
                   "A B C");
    }


    // ---- Ogg Vorbis / Opus --------------------------------------------
    // Repeated GENRE entries; comment packet padded past 255 bytes
    // and split one segment per page (reassembly before parsing).
    {
        const QString p = writeFile(dir, "song.ogg", oggVorbis({
            "TITLE=Journey in Satchidananda",
            "ARTIST=Alice Coltrane",
            "ALBUM=Journey in Satchidananda",
            QByteArray("DESCRIPTION=") + QByteArray(300, 'x'),
            "GENRE=Jazz", "genre=Fusion", "COMPOSER=Alice Coltrane"},
            true));
        const TrackTags::Tags oggTags = TrackTags::fromEmbedded(p);
        expectTags("ogg vorbis", oggTags, "Jazz|Fusion",
                   "Alice Coltrane");
        expectIdentity("ogg vorbis", oggTags,
                       "Journey in Satchidananda", "Alice Coltrane",
                       "Journey in Satchidananda");
    }
    {
        const QString p = writeFile(dir, "song.opus", oggOpus({
            "TITLE=An Ending (Ascent)", "ARTIST=Brian Eno",
            "ALBUM=Apollo", "GENRE=Ambient", "COMPOSER=Brian Eno"}));
        const TrackTags::Tags opusTags = TrackTags::fromEmbedded(p);
        expectTags("opus tags", opusTags, "Ambient", "Brian Eno");
        expectIdentity("opus", opusTags, "An Ending (Ascent)",
                       "Brian Eno", "Apollo");
    }
    {
        const QString p = writeFile(dir, "bare.ogg",
                                    oggVorbis({"TITLE=Only"}));
        const TrackTags::Tags bare = TrackTags::fromEmbedded(p);
        expectTags("ogg untagged", bare, "", "");
        // Title-only tag: artist/album keep the fallback, per field.
        expectIdentity("ogg title only", bare, "Only",
                       "Fallback Artist", "Fallback Album");
        const QString p2 = writeFile(
            dir, "corrupt2.ogg", oggPage(1, 0, 0, {255, 255}, "short"));
        expectTags("corrupt ogg page", TrackTags::fromEmbedded(p2),
                   "", "");
    }

    // FLAC-in-Ogg + Speex (formerly the labelled unread gap).
    {
        const QString p = writeFile(dir, "song.oga", oggFlac({
            "TITLE=Blue in Green", "ARTIST=Miles Davis",
            "ALBUM=Kind of Blue", "GENRE=Jazz",
            "COMPOSER=Bill Evans"}));
        const TrackTags::Tags tags = TrackTags::fromEmbedded(p);
        expectTags("flac-in-ogg", tags, "Jazz", "Bill Evans");
        expectIdentity("flac-in-ogg", tags, "Blue in Green",
                       "Miles Davis", "Kind of Blue");
    }
    {
        // Header count 0 (some muxers): still found, bounded scan.
        const QString p = writeFile(dir, "zero.oga", oggFlac({
            "TITLE=Zero Count", "GENRE=Modal"}, 0));
        expectTags("flac-in-ogg zero count",
                   TrackTags::fromEmbedded(p), "Modal", "");
    }
    {
        // No comment block: last block ends the search, an audio
        // packet shaped like a comment block is never read as tags.
        quint32 seq = 0;
        QByteArray id = QByteArray("\x7f""FLAC", 5);
        id += char(1); id += char(0); id += char(0); id += char(1);
        id += "fLaC" + flacBlock(0, QByteArray(34, '\0'), true);
        const QString p = writeFile(dir, "bare.oga",
            oggPacketPages(9, seq, id)
            + oggPacketPages(9, seq, flacBlock(4, vorbisBody(
                {"TITLE=Audio Impostor", "GENRE=Fake"}), true)));
        expectTags("flac-in-ogg no comment",
                   TrackTags::fromEmbedded(p), "", "");
        expectIdentity("flac-in-ogg no comment",
                       TrackTags::fromEmbedded(p), "Fallback Title",
                       "Fallback Artist", "Fallback Album");
    }
    {
        const QString p = writeFile(dir, "voice.spx", oggSpeex({
            "TITLE=Lecture One", "ARTIST=Speaker",
            "GENRE=Speech", "COMPOSER=Speaker"}));
        const TrackTags::Tags tags = TrackTags::fromEmbedded(p);
        expectTags("speex", tags, "Speech", "Speaker");
        expectIdentity("speex", tags, "Lecture One", "Speaker",
                       "Fallback Album");
    }

    // ---- WAV ------------------------------------------------------------
    // LIST INFO only (after an odd-sized data chunk: pad byte).
    {
        const QString p = writeFile(dir, "info.wav", wavFile(
            wavChunk("data", QByteArray(101, '\x55'))
            + wavInfo({{"INAM", "Move On Up"},
                       {"IART", "Curtis Mayfield"},
                       {"IPRD", "Curtis"},
                       {"IGNR", "Soul"}, {"ICOM", "Curtis Mayfield"}})));
        const TrackTags::Tags infoTags = TrackTags::fromEmbedded(p);
        expectTags("wav info", infoTags, "Soul", "Curtis Mayfield");
        expectIdentity("wav info", infoTags, "Move On Up",
                       "Curtis Mayfield", "Curtis");
    }
    // ID3 chunk wins its fields; INFO fills the missing ones.
    {
        const QByteArray tag = id3Tag(
            textFrame("TCON", "Funk", 3)
                + textFrame("TIT2", "ID3 Title", 3), 3);
        const QString p = writeFile(dir, "both.wav", wavFile(
            wavChunk("id3 ", tag)
            + wavInfo({{"INAM", "INFO Title"},
                       {"IART", "Parliament"},
                       {"IPRD", "Mothership Connection"},
                       {"IGNR", "Soul"}, {"IMUS", "George Clinton"}})));
        const TrackTags::Tags bothTags = TrackTags::fromEmbedded(p);
        expectTags("wav id3 over info", bothTags, "Funk",
                   "George Clinton");
        expectIdentity("wav id3 title, info rest", bothTags,
                       "ID3 Title", "Parliament",
                       "Mothership Connection");
    }
    // RF64: ds64 carries the real data size; INFO sits after data.
    {
        QByteArray ds64 = le32(0) + le32(0)
                        + le32(4) + le32(0)
                        + le32(0) + le32(0) + le32(0);
        QByteArray dataHead = "data" + le32(0xFFFFFFFF)
                            + QByteArray(4, '\x55');
        const QString p = writeFile(dir, "rf64.wav", wavFile(
            wavChunk("ds64", ds64) + dataHead
            + wavInfo({{"IGNR", "Blues"}}), "RF64"));
        expectTags("rf64 info", TrackTags::fromEmbedded(p), "Blues",
                   "");
    }
    // RIFX big-endian sizes; truncated chunk invents nothing.
    {
        const QString p = writeFile(dir, "rifx.wav", wavFile(
            wavInfo({{"IGNR", "Gospel"}}, true), "RIFX"));
        expectTags("rifx info", TrackTags::fromEmbedded(p), "Gospel",
                   "");
        const QString p2 = writeFile(
            dir, "trunc.wav",
            wavFile(QByteArray("LIST") + le32(0x7FFFFFFF) + "INFO"));
        expectTags("truncated wav", TrackTags::fromEmbedded(p2),
                   "", "");
    }

    // ---- title/artist/album identity -----------------------------------
    // resolveDisplay alone: empty, partial and album-artist-only.
    {
        expectIdentity("resolve empty", TrackTags::Tags{},
                       "Fallback Title", "Fallback Artist",
                       "Fallback Album");
        TrackTags::Tags titleOnly;
        titleOnly.title = QStringLiteral("Tagged Title");
        expectIdentity("resolve title only", titleOnly, "Tagged Title",
                       "Fallback Artist", "Fallback Album");
        TrackTags::Tags albumArtistOnly;
        albumArtistOnly.albumArtists = {QStringLiteral("The Band")};
        expectIdentity("resolve album artist", albumArtistOnly,
                       "Fallback Title", "The Band", "Fallback Album");
        TrackTags::Tags both;
        both.artists = {QStringLiteral("Singer")};
        both.albumArtists = {QStringLiteral("The Band")};
        expectIdentity("resolve artist wins", both, "Fallback Title",
                       "Singer", "Fallback Album");
        // Grouping artist: tagged album artist when present, else
        // the resolved artist (compilation vs ordinary album).
        expect("resolve albumArtist tagged",
               TrackTags::resolveDisplay(both, "T", "F", "A")
                   .albumArtist,
               "The Band");
        expect("resolve albumArtist album-only",
               TrackTags::resolveDisplay(albumArtistOnly, "T", "F",
                                         "A")
                   .albumArtist,
               "The Band");
        TrackTags::Tags artistOnly;
        artistOnly.artists = {QStringLiteral("Singer")};
        expect("resolve albumArtist falls back to artist",
               TrackTags::resolveDisplay(artistOnly, "T", "F", "A")
                   .albumArtist,
               "Singer");
        expect("resolve albumArtist untagged fallback",
               TrackTags::resolveDisplay(TrackTags::Tags{}, "T",
                                         "Fallback Artist", "A")
                   .albumArtist,
               "Fallback Artist");
    }
    // ID3v2.3 full identity, UTF-16 title; TPE1 wins over TPE2.
    {
        QByteArray frames = frame(
            "TIT2",
            QByteArray(1, char(1))
                + utf16("So What", false, true), 3);
        frames += textFrame("TPE2", "Album Artist", 3);
        frames += textFrame("TPE1", "Miles Davis", 3);
        frames += textFrame("TALB", "Kind of Blue", 3);
        const QString p = writeFile(dir, "identity.mp3",
                                    id3Tag(frames, 3) + "audio");
        const TrackTags::Tags tags = TrackTags::fromEmbedded(p);
        expectIdentity("id3v2.3 identity", tags, "So What",
                       "Miles Davis", "Kind of Blue");
        expect("id3v2.3 albumArtists kept",
               tags.albumArtists.join("|"), "Album Artist");
    }
    // Album-artist-only ID3 (compilation style): shown as artist.
    {
        const QString p = writeFile(
            dir, "compilation.mp3",
            id3Tag(textFrame("TIT2", "Track One", 3)
                       + textFrame("TPE2", "Various Artists", 3)
                       + textFrame("TALB", "Now Compilation", 3), 3)
                + "audio");
        expectIdentity("id3 album artist only",
                       TrackTags::fromEmbedded(p), "Track One",
                       "Various Artists", "Now Compilation");
    }
    // ID3v2.4: NUL-separated artists join, deduped; a second title
    // value in the same frame does not extend the first.
    {
        QByteArray artist = QByteArray(1, char(3))
            + QByteArray("Alice\0Bob\0alice", 15);
        QByteArray title = QByteArray(1, char(3))
            + QByteArray("First Title\0Second Title", 24);
        const QString p = writeFile(
            dir, "multi.mp3",
            id3Tag(frame("TPE1", artist, 4) + frame("TIT2", title, 4),
                   4)
                + "audio");
        expectIdentity("id3v2.4 multi artist",
                       TrackTags::fromEmbedded(p), "First Title",
                       "Alice, Bob", "Fallback Album");
    }
    // ID3v2.2 short ids TT2/TP1/TP2/TAL.
    {
        auto frame22 = [](const QByteArray& id, const QByteArray& body) {
            return id + QByteArray(1, char(0)) + QByteArray(1, char(0))
                + char(body.size()) + body;
        };
        auto text22 = [&frame22](const QByteArray& id,
                                 const QByteArray& value) {
            return frame22(id, QByteArray(1, char(0)) + value);
        };
        QByteArray frames = text22("TT2", "Old Song")
            + text22("TP1", "Old Artist")
            + text22("TP2", "Old Album Artist")
            + text22("TAL", "Old Album");
        const QString p = writeFile(dir, "identity22.mp3",
                                    id3Tag(frames, 2) + "audio");
        expectIdentity("id3v2.2 identity", TrackTags::fromEmbedded(p),
                       "Old Song", "Old Artist", "Old Album");
    }
    // Whitespace-only identity tags count as absent: full fallback.
    // A messy real title collapses like other values.
    {
        QByteArray frames = textFrame("TIT2", "   ", 3)
            + textFrame("TPE1", "\t \n", 3)
            + textFrame("TALB", "", 3);
        const QString p = writeFile(dir, "blank.mp3",
                                    id3Tag(frames, 3) + "audio");
        expectIdentity("blank tags fallback",
                       TrackTags::fromEmbedded(p), "Fallback Title",
                       "Fallback Artist", "Fallback Album");
        const QString p2 = writeFile(
            dir, "messy-title.mp3",
            id3Tag(textFrame("TIT2", "  A\n  Song\t Title  ", 3), 3)
                + "audio");
        expectIdentity("messy title", TrackTags::fromEmbedded(p2),
                       "A Song Title", "Fallback Artist",
                       "Fallback Album");
    }
    // Compressed identity frame is unreadable, not misread; the
    // following artist frame still lands and title falls back.
    {
        QByteArray frames = frame("TIT2",
                                  QByteArray(1, char(3)) + "Garbage",
                                  3, 0x80);
        frames += textFrame("TPE1", "Real Artist", 3);
        const QString p = writeFile(dir, "compressed-title.mp3",
                                    id3Tag(frames, 3) + "audio");
        expectIdentity("compressed title skipped",
                       TrackTags::fromEmbedded(p), "Fallback Title",
                       "Real Artist", "Fallback Album");
    }
    // Truncated identity frame: nothing invented, full fallback.
    {
        QByteArray tag = id3Tag(textFrame("TIT2", "Cut Off", 3), 3);
        tag.chop(4);
        const QString p = writeFile(dir, "trunc-title.mp3", tag);
        expectIdentity("truncated title fallback",
                       TrackTags::fromEmbedded(p), "Fallback Title",
                       "Fallback Artist", "Fallback Album");
    }
    // ID3 sniffed by magic, not extension: tagged AAC identity.
    {
        const QString p = writeFile(
            dir, "tagged.aac",
            id3Tag(textFrame("TIT2", "AAC Song", 3)
                       + textFrame("TPE1", "AAC Artist", 3), 3)
                + "audio");
        expectIdentity("tagged aac", TrackTags::fromEmbedded(p),
                       "AAC Song", "AAC Artist", "Fallback Album");
    }
    // MP4: aART-only artist, several ©ART data boxes join, first
    // ©nam data box wins.
    {
        QByteArray ilst = box("aART", dataBox("Only Album Artist"))
            + box(QByteArray("\xA9nam", 4),
                  dataBox("First") + dataBox("Second"));
        QByteArray mp4 = box("ftyp", "M4A \x00\x00\x00\x00")
            + box("moov", box("udta", box("meta",
                QByteArray(4, '\0') + box("ilst", ilst))));
        const QString p = writeFile(dir, "aart.m4a", mp4);
        expectIdentity("mp4 aart only", TrackTags::fromEmbedded(p),
                       "First", "Only Album Artist",
                       "Fallback Album");

        ilst = box(QByteArray("\xA9" "ART", 4),
                   dataBox("Alice") + dataBox("Bob")
                       + dataBox("Alice"));
        mp4 = box("ftyp", "M4A \x00\x00\x00\x00")
            + box("moov", box("udta", box("meta",
                QByteArray(4, '\0') + box("ilst", ilst))));
        const QString p2 = writeFile(dir, "duo.m4a", mp4);
        expectIdentity("mp4 multi artist", TrackTags::fromEmbedded(p2),
                       "Fallback Title", "Alice, Bob",
                       "Fallback Album");
    }
    // Vorbis "ALBUM ARTIST" spelling, album-artist-only.
    {
        const QString p = writeFile(dir, "albumartist.ogg",
                                    oggVorbis({
                                        "TITLE=Song",
                                        "ALBUM ARTIST=The Band",
                                        "ALBUM=The Album"}));
        expectIdentity("vorbis album artist",
                       TrackTags::fromEmbedded(p), "Song", "The Band",
                       "The Album");
    }
    // WAV INFO album: IALB alone is used; IPRD beats IALB in
    // either order.
    {
        const QString p = writeFile(dir, "ialb.wav", wavFile(
            wavInfo({{"IALB", "IALB Album"}})));
        expectIdentity("wav ialb", TrackTags::fromEmbedded(p),
                       "Fallback Title", "Fallback Artist",
                       "IALB Album");
        const QString p2 = writeFile(dir, "ialb-iprd.wav", wavFile(
            wavInfo({{"IALB", "IALB Album"}, {"IPRD", "IPRD Album"}})));
        expectIdentity("wav iprd after ialb",
                       TrackTags::fromEmbedded(p2), "Fallback Title",
                       "Fallback Artist", "IPRD Album");
        const QString p3 = writeFile(dir, "iprd-ialb.wav", wavFile(
            wavInfo({{"IPRD", "IPRD Album"}, {"IALB", "IALB Album"}})));
        expectIdentity("wav iprd before ialb",
                       TrackTags::fromEmbedded(p3), "Fallback Title",
                       "Fallback Artist", "IPRD Album");
    }
    // Corrupt containers: identity falls back wholesale.
    {
        const QString p = writeFile(dir, "corrupt-id.m4a",
                                    box("ftyp", "M4A \x00\x00\x00\x00")
                                        + be32(0xFFFFFFF0) + "moov"
                                        + "junk");
        expectIdentity("corrupt mp4 fallback",
                       TrackTags::fromEmbedded(p), "Fallback Title",
                       "Fallback Artist", "Fallback Album");
        expectIdentity("missing file fallback",
                       TrackTags::fromEmbedded(
                           dir.filePath("nope.mp3")),
                       "Fallback Title", "Fallback Artist",
                       "Fallback Album");
    }

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
