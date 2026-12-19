// Standalone harness for src/tracktags.cpp: ID3v2.2/2.3/2.4
// TCON/TCOM (encodings, numeric refs, refinements, multi-value,
// unsynchronisation, big cover-art frame skipped), ID3v1 trailer
// fallback, FLAC Vorbis GENRE/COMPOSER (repeated entries), MP4
// ©gen/gnre/©wrt (precedence, moov after mdat), Ogg Vorbis/Opus
// comments (multi-page packets), WAV id3/INFO/RF64, dedupe/casing, and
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
    // ID3v1 trailer only (genre byte), and 255 = none.
    {
        QByteArray audio(500, 'a');
        QByteArray trailer(128, '\0');
        trailer.replace(0, 3, "TAG");
        trailer[127] = char(8); // Jazz
        const QString p = writeFile(dir, "v1.mp3", audio + trailer);
        expectTags("id3v1 genre", TrackTags::fromEmbedded(p), "Jazz", "");
        trailer[127] = char(255);
        const QString p2 = writeFile(dir, "v1none.mp3", audio + trailer);
        expectTags("id3v1 none", TrackTags::fromEmbedded(p2), "", "");
    }
    // ID3v2 genre wins over the ID3v1 trailer.
    {
        QByteArray trailer(128, '\0');
        trailer.replace(0, 3, "TAG");
        trailer[127] = char(8);
        const QString p = writeFile(
            dir, "both.mp3",
            id3Tag(textFrame("TCON", "Metal", 3), 3) + "audio" + trailer);
        expectTags("v2 beats v1", TrackTags::fromEmbedded(p), "Metal", "");
    }

    // ---- FLAC Vorbis comments -------------------------------------------
    {
        auto entry = [](const QByteArray& s) {
            return le32(quint32(s.size())) + s;
        };
        QByteArray comment = le32(6) + "vendor" + le32(5);
        comment += entry("GENRE=Electronic");
        comment += entry("genre=IDM");       // keys case-insensitive
        comment += entry("COMPOSER=Aphex Twin");
        comment += entry("TITLE=Ignored");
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
        expectTags("flac", TrackTags::fromEmbedded(p), "Electronic|IDM",
                   "Aphex Twin");
    }

    // ---- MP4 ©gen / ©wrt, moov after mdat --------------------------------
    {
        QByteArray ilst = box(QByteArray("\xA9gen", 4),
                              dataBox("Hip-Hop"))
            + box(QByteArray("\xA9wrt", 4),
                  dataBox(utf16("J Dilla", true, false), 2));
        QByteArray moov = box("moov", box("udta",
            box("meta", QByteArray(4, '\0') + box("ilst", ilst))));
        QByteArray mp4 = box("ftyp", "M4A \x00\x00\x00\x00")
            + box("mdat", QByteArray(1000, 'a')) + moov;
        const QString p = writeFile(dir, "song.m4a", mp4);
        expectTags("mp4 text", TrackTags::fromEmbedded(p), "Hip-Hop",
                   "J Dilla");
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
            "TITLE=Song",
            QByteArray("DESCRIPTION=") + QByteArray(300, 'x'),
            "GENRE=Jazz", "genre=Fusion", "COMPOSER=Alice Coltrane"},
            true));
        expectTags("ogg vorbis", TrackTags::fromEmbedded(p),
                   "Jazz|Fusion", "Alice Coltrane");
    }
    {
        const QString p = writeFile(dir, "song.opus", oggOpus({
            "GENRE=Ambient", "COMPOSER=Brian Eno"}));
        expectTags("opus tags", TrackTags::fromEmbedded(p),
                   "Ambient", "Brian Eno");
    }
    {
        const QString p = writeFile(dir, "bare.ogg",
                                    oggVorbis({"TITLE=Only"}));
        expectTags("ogg untagged", TrackTags::fromEmbedded(p), "", "");
        const QString p2 = writeFile(
            dir, "corrupt2.ogg", oggPage(1, 0, 0, {255, 255}, "short"));
        expectTags("corrupt ogg page", TrackTags::fromEmbedded(p2),
                   "", "");
    }

    // ---- WAV ------------------------------------------------------------
    // LIST INFO only (after an odd-sized data chunk: pad byte).
    {
        const QString p = writeFile(dir, "info.wav", wavFile(
            wavChunk("data", QByteArray(101, '\x55'))
            + wavInfo({{"IGNR", "Soul"}, {"ICOM", "Curtis Mayfield"}})));
        expectTags("wav info", TrackTags::fromEmbedded(p), "Soul",
                   "Curtis Mayfield");
    }
    // ID3 chunk wins the genre; INFO fills the missing composer.
    {
        const QByteArray tag = id3Tag(textFrame("TCON", "Funk", 3), 3);
        const QString p = writeFile(dir, "both.wav", wavFile(
            wavChunk("id3 ", tag)
            + wavInfo({{"IGNR", "Soul"}, {"IMUS", "George Clinton"}})));
        expectTags("wav id3 over info", TrackTags::fromEmbedded(p),
                   "Funk", "George Clinton");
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

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
