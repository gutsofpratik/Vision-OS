// Standalone harness for src/lyrics.cpp: LRC variants (offset,
// repeated-line stamps, enhanced word tags, metadata, plain text),
// crafted ID3v2.2/2.3/2.4 (USLT encodings, SYLT), FLAC Vorbis
// comments, MP4 ©lyr (UTF-8/UTF-16, moov after mdat), sidecar
// discovery, sidecar-vs-embedded precedence, indexAt boundaries and
// Ogg Vorbis/Opus comments (multi-page packets), WAV id3/INFO/RF64,
// corrupt/truncated fixtures. Temp dir only; no real library touched.
#include "lyrics.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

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
static void expectNum(const QString& what, qint64 got, qint64 want) {
    expect(what, QString::number(got), QString::number(want));
}
static void expectTrue(const QString& what, bool cond) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", qPrintable(what)); }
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
                        int major) {
    QByteArray b = id;
    b += major == 4 ? syncsafe(quint32(body.size()))
                    : be32(quint32(body.size()));
    b += QByteArray(2, '\0'); // flags
    b += body;
    return b;
}
static QByteArray id3(int major, const QByteArray& frames,
                      quint8 flags = 0) {
    QByteArray b = "ID3";
    b += char(major); b += char(0); b += char(flags);
    b += syncsafe(quint32(frames.size()));
    b += frames;
    b += QByteArray(64, '\x55'); // fake audio after the tag
    return b;
}
static QByteArray usltBody(int encoding, const QByteArray& descriptor,
                           const QByteArray& text) {
    QByteArray b;
    b += char(encoding);
    b += "eng";
    b += descriptor;
    b += (encoding == 1 || encoding == 2) ? QByteArray(2, '\0')
                                          : QByteArray(1, '\0');
    b += text;
    return b;
}
static QByteArray flac(const QList<QByteArray>& comments) {
    QByteArray comment;
    comment += le32(6); comment += "vendor";
    comment += le32(quint32(comments.size()));
    for (const QByteArray& c : comments) {
        comment += le32(quint32(c.size()));
        comment += c;
    }
    QByteArray b = "fLaC";
    // STREAMINFO block (type 0, 34 bytes, not last), then comment.
    b += char(0x00); b += QByteArray("\x00\x00\x22", 3);
    b += QByteArray(34, '\0');
    b += char(0x84); // last block, type 4
    b += char((comment.size() >> 16) & 0xFF);
    b += char((comment.size() >> 8) & 0xFF);
    b += char(comment.size() & 0xFF);
    b += comment;
    b += QByteArray(64, '\x55');
    return b;
}
static QByteArray box(const QByteArray& type, const QByteArray& body) {
    return be32(quint32(body.size() + 8)) + type + body;
}
static QByteArray mp4(const QByteArray& lyrText, quint32 dataType,
                      bool moovLast) {
    QByteArray data = be32(dataType) + be32(0) + lyrText;
    QByteArray ilst = box(QByteArray("\xA9lyr", 4), box("data", data));
    QByteArray meta = box("meta", QByteArray(4, '\0') + box("ilst", ilst));
    QByteArray moov = box("moov", box("udta", meta));
    QByteArray ftyp = box("ftyp", "M4A " + be32(0) + "M4A mp42");
    QByteArray mdat = box("mdat", QByteArray(4096, '\x55'));
    return moovLast ? ftyp + mdat + moov : ftyp + moov + mdat;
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
    using Lyrics::Document;

    // ---- LRC: basic synced + metadata + indexAt ----------------------
    Document d = Lyrics::parseText(
        "[ti:Blue Sky]\n[ar:Some One]\n[al:Record]\n"
        "[00:01.00]First line\n[00:05.50]Second line\n"
        "[01:02]Third line\n");
    expectTrue("lrc synced", d.synced);
    expectNum("lrc lines", d.lines.size(), 3);
    expect("lrc title", d.title, "Blue Sky");
    expect("lrc artist", d.artist, "Some One");
    expectNum("lrc t0", d.lines[0].timeMs, 1000);
    expectNum("lrc t1", d.lines[1].timeMs, 5500);
    expectNum("lrc t2", d.lines[2].timeMs, 62000);
    expect("lrc text", d.lines[1].text, "Second line");
    expectNum("index before first", d.indexAt(999), -1);
    expectNum("index at first", d.indexAt(1000), 0);
    expectNum("index between", d.indexAt(5499), 0);
    expectNum("index at second", d.indexAt(5500), 1);
    expectNum("index past end", d.indexAt(999999), 2);

    // Fraction widths: tenths, centis, millis, colon fraction.
    d = Lyrics::parseText("[00:01.5]a\n[00:02.05]b\n[00:03.005]c\n"
                          "[00:04:25]d\n[2:00.00]e\n");
    expectNum("frac tenths", d.lines[0].timeMs, 1500);
    expectNum("frac centis", d.lines[1].timeMs, 2050);
    expectNum("frac millis", d.lines[2].timeMs, 3005);
    expectNum("frac colon", d.lines[3].timeMs, 4250);
    expectNum("one-digit minutes", d.lines[4].timeMs, 120000);

    // Repeated chorus: multiple stamps, one line; unsorted input.
    d = Lyrics::parseText("[00:30.00][00:10.00]Chorus\n"
                          "[00:20.00]Verse\n");
    expectNum("repeat lines", d.lines.size(), 3);
    expectNum("repeat sorted 0", d.lines[0].timeMs, 10000);
    expect("repeat sorted text", d.lines[0].text, "Chorus");
    expectNum("repeat sorted 2", d.lines[2].timeMs, 30000);

    // Offset: + shifts earlier, clamped at 0; - shifts later.
    d = Lyrics::parseText("[offset:+500]\n[00:01.00]a\n[00:00.20]b\n");
    expectNum("offset clamped", d.lines[0].timeMs, 0);
    expectNum("offset applied", d.lines[1].timeMs, 500);
    d = Lyrics::parseText("[offset:-250]\n[00:01.00]a\n");
    expectNum("offset negative", d.lines[0].timeMs, 1250);
    // Batch628: a hostile/corrupt offset at the qint64 edge must
    // saturate, never signed-overflow into a wrapped (clamped-to-0)
    // time; the opposite edge clamps to 0 as before.
    d = Lyrics::parseText(
        "[offset:-9223372036854775808]\n[00:01.00]a\n");
    expectTrue("offset extreme saturates",
               d.synced && d.lines.size() == 1
                   && d.lines[0].timeMs > 1000);
    d = Lyrics::parseText(
        "[offset:+9223372036854775807]\n[00:01.00]a\n");
    expectNum("offset extreme clamps", d.lines[0].timeMs, 0);
    // Batch628: LRC stamps are ASCII digits. Non-ASCII decimal
    // digits (Arabic-Indic here) used to pass QChar::isDigit()
    // then toInt() to 0, silently syncing the line at 0:00
    // instead of leaving the row as plain text.
    d = Lyrics::parseText(
        QString::fromUtf8("[\xd9\xa1\xd9\xa2:\xd9\xa3\xd9\xa4]nope\n"
                          "plain words\n"));
    expectTrue("non-ascii stamp unsynced", !d.synced);
    expectNum("non-ascii stamp lines", d.lines.size(), 2);
    d = Lyrics::parseText(
        QString::fromUtf8("[00:01.\xd9\xa5]nope\nplain words\n"));
    expectTrue("non-ascii fraction unsynced", !d.synced);

    // Enhanced word tags stripped; instrumental (empty) line kept;
    // untimestamped credit rows dropped in a synced document.
    d = Lyrics::parseText("credit row\n[00:01.00]<00:01.00>Hello "
                          "<00:01.50>world\n[00:05.00]\n"
                          "[00:09.00]Again\n");
    expectNum("enhanced lines", d.lines.size(), 3);
    expect("enhanced text", d.lines[0].text, "Hello world");
    expect("instrumental empty", d.lines[1].text, "");
    expectNum("instrumental time", d.lines[1].timeMs, 5000);

    // Section label is lyric text, not metadata.
    d = Lyrics::parseText("[00:01.00][Chorus]\n[00:02.00]Sing\n");
    expect("section label", d.lines[0].text, "[Chorus]");

    // Bad stamps are not timestamps (seconds >= 60).
    d = Lyrics::parseText("[00:75.00]nope\nplain words\n");
    expectTrue("bad stamp unsynced", !d.synced);
    expectNum("bad stamp lines", d.lines.size(), 2);

    // Plain text: stanzas kept, blank runs collapsed, edges trimmed.
    d = Lyrics::parseText("\n\nFirst\nSecond\n\n\n\nThird\n\n");
    expectTrue("plain unsynced", !d.synced);
    expectNum("plain lines", d.lines.size(), 4);
    expect("plain stanza blank", d.lines[2].text, "");
    expectNum("plain indexAt", d.indexAt(5000), -1);
    expectTrue("empty text", Lyrics::parseText("  \n\n").isEmpty());
    expectTrue("metadata only",
               Lyrics::parseText("[ti:X]\n[ar:Y]\n").isEmpty());
    expectTrue("all-empty synced",
               Lyrics::parseText("[00:01.00]\n[00:02.00]\n").isEmpty());
    // CRLF + BOM.
    d = Lyrics::parseText(QString(QChar(0xFEFF))
                          + "[00:01.00]a\r\n[00:02.00]b\r\n");
    expectNum("crlf bom lines", d.lines.size(), 2);

    // ---- ID3 ----------------------------------------------------------
    // v2.3 USLT, UTF-8, descriptor present.
    QString path = writeFile(dir, "uslt.mp3", id3(3, frame("USLT",
        usltBody(3, "desc", "Line one\nLine two"), 3)));
    d = Lyrics::fromEmbedded(path);
    expectTrue("uslt unsynced", !d.synced && d.lines.size() == 2);
    expect("uslt text", d.lines[0].text, "Line one");

    // v2.3 USLT, UTF-16LE with BOM.
    path = writeFile(dir, "uslt16.mp3", id3(3, frame("USLT",
        usltBody(1, utf16("d", false, true),
                 utf16("Héllo wörld", false, true)), 3)));
    d = Lyrics::fromEmbedded(path);
    expect("uslt utf16", d.lines.value(0).text,
           QString::fromUtf8("Héllo wörld"));

    // v2.4 USLT carrying LRC timestamps -> synced; syncsafe frame size.
    path = writeFile(dir, "uslt-lrc.mp3", id3(4, frame("USLT",
        usltBody(3, "", "[00:03.00]Embedded synced\n"
                        "[00:07.00]Second\n"), 4)));
    d = Lyrics::fromEmbedded(path);
    expectTrue("uslt lrc synced", d.synced);
    expectNum("uslt lrc time", d.lines.value(0).timeMs, 3000);

    // v2.2 ULT, Latin-1, 3-byte frame size.
    {
        QByteArray body = usltBody(0, "", QByteArray("Caf\xE9 line"));
        QByteArray frames = "ULT";
        frames += char((body.size() >> 16) & 0xFF);
        frames += char((body.size() >> 8) & 0xFF);
        frames += char(body.size() & 0xFF);
        frames += body;
        path = writeFile(dir, "ult.mp3", id3(2, frames));
        d = Lyrics::fromEmbedded(path);
        expect("v22 ult latin1", d.lines.value(0).text,
               QString::fromUtf8("Café line"));
    }

    // SYLT (ms) beats USLT in the same tag.
    {
        QByteArray sylt;
        sylt += char(3); sylt += "eng"; sylt += char(2); sylt += char(1);
        sylt += char('\0'); // empty descriptor
        sylt += "Sung first"; sylt += char('\0'); sylt += be32(1500);
        sylt += "Sung second"; sylt += char('\0'); sylt += be32(4500);
        QByteArray frames = frame("USLT",
                                 usltBody(3, "", "plain fallback"), 3)
                          + frame("SYLT", sylt, 3);
        path = writeFile(dir, "sylt.mp3", id3(3, frames));
        d = Lyrics::fromEmbedded(path);
        expectTrue("sylt synced", d.synced);
        expectNum("sylt lines", d.lines.size(), 2);
        expectNum("sylt time", d.lines.value(1).timeMs, 4500);
        expect("sylt text", d.lines.value(0).text, "Sung first");
    }

    // SYLT in MPEG-frame timestamps: skipped, USLT still used.
    {
        QByteArray sylt;
        sylt += char(3); sylt += "eng"; sylt += char(1); sylt += char(1);
        sylt += char('\0');
        sylt += "frames"; sylt += char('\0'); sylt += be32(100);
        QByteArray frames = frame("SYLT", sylt, 3)
            + frame("USLT", usltBody(3, "", "uslt wins"), 3);
        path = writeFile(dir, "sylt-frames.mp3", id3(3, frames));
        d = Lyrics::fromEmbedded(path);
        expectTrue("sylt frames skipped", !d.synced);
        expect("sylt frames fallback", d.lines.value(0).text, "uslt wins");
    }

    // Other frames before USLT are skipped by size.
    path = writeFile(dir, "skip.mp3", id3(3,
        frame("TIT2", QByteArray("\x03Title", 6), 3)
        + frame("USLT", usltBody(3, "", "after title"), 3)));
    d = Lyrics::fromEmbedded(path);
    expect("frame skip", d.lines.value(0).text, "after title");

    // ---- FLAC ---------------------------------------------------------
    path = writeFile(dir, "song.flac", flac({
        "TITLE=Song", "LYRICS=Flac line one\nFlac line two",
        "UNSYNCEDLYRICS=other"}));
    d = Lyrics::fromEmbedded(path);
    expect("flac lyrics wins", d.lines.value(0).text, "Flac line one");
    path = writeFile(dir, "song2.flac", flac({
        "unsyncedlyrics=[00:02.00]Timed flac\n[00:04.00]Next"}));
    d = Lyrics::fromEmbedded(path);
    expectTrue("flac lrc synced", d.synced);
    path = writeFile(dir, "song3.flac", flac({"TITLE=Only"}));
    expectTrue("flac no lyrics", Lyrics::fromEmbedded(path).isEmpty());

    // ---- MP4 ----------------------------------------------------------
    path = writeFile(dir, "song.m4a",
                     mp4("Mp4 line\nSecond", 1, false));
    d = Lyrics::fromEmbedded(path);
    expect("mp4 utf8", d.lines.value(0).text, "Mp4 line");
    path = writeFile(dir, "song-utf16.m4a",
                     mp4(utf16("Utf16 line", true, false), 2, true));
    d = Lyrics::fromEmbedded(path);
    expect("mp4 utf16 moov-last", d.lines.value(0).text, "Utf16 line");

    // ---- sidecar + precedence ----------------------------------------
    const QString track = writeFile(dir, "track.mp3", id3(3, frame(
        "USLT", usltBody(3, "", "embedded plain"), 3)));
    QString source, sourceName;
    d = Lyrics::loadForTrack(track, &source, &sourceName);
    expect("precedence embedded only", source, "embedded");
    expect("precedence embedded text", d.lines.value(0).text,
           "embedded plain");

    // Plain sidecar beats plain embedded (user-editable copy wins).
    writeFile(dir, "track.lrc", "sidecar plain\n");
    d = Lyrics::loadForTrack(track, &source, &sourceName);
    expect("precedence sidecar plain", source, "sidecar");
    expect("precedence sidecar name", sourceName, "track.lrc");
    expect("precedence sidecar text", d.lines.value(0).text,
           "sidecar plain");

    // Synced embedded beats plain sidecar.
    const QString track2 = writeFile(dir, "track2.mp3", id3(3, frame(
        "USLT", usltBody(3, "", "[00:01.00]embedded synced"), 3)));
    writeFile(dir, "track2.lrc", "sidecar plain\n");
    d = Lyrics::loadForTrack(track2, &source, &sourceName);
    expect("precedence synced embedded", source, "embedded");
    expectTrue("precedence synced flag", d.synced);

    // Synced sidecar beats synced embedded; .LRC case + UTF-16 sidecar.
    const QString track3 = writeFile(dir, "track3.flac", flac({
        "LYRICS=[00:01.00]embedded synced"}));
    writeFile(dir, "track3.LRC",
              utf16("[00:02.00]sidecar synced\n", false, true));
    d = Lyrics::loadForTrack(track3, &source, &sourceName);
    expect("precedence synced sidecar", source, "sidecar");
    expect("precedence synced sidecar name", sourceName, "track3.LRC");
    expect("precedence synced sidecar text", d.lines.value(0).text,
           "sidecar synced");

    // "<file>.lrc" form.
    const QString track4 = writeFile(dir, "track4.ogg",
                                     QByteArray("OggS....", 8));
    writeFile(dir, "track4.ogg.lrc", "[00:01.00]ogg sidecar\n");
    d = Lyrics::loadForTrack(track4, &source, &sourceName);
    expect("sidecar full-name form", d.lines.value(0).text,
           "ogg sidecar");

    // No lyrics anywhere: empty, no source, nothing invented.
    const QString bare = writeFile(dir, "bare.wav",
                                   QByteArray("RIFF....WAVE", 12));
    d = Lyrics::loadForTrack(bare, &source, &sourceName);
    expectTrue("bare empty", d.isEmpty());
    expect("bare source", source, "");
    expectTrue("missing file empty",
               Lyrics::loadForTrack(dir.filePath("nope.mp3")).isEmpty());

    // ---- corrupt fixtures: empty, never a crash ----------------------
    path = writeFile(dir, "trunc.mp3",
                     QByteArray("ID3\x03\x00\x00\x00\x00\x10\x00US", 12));
    expectTrue("truncated id3", Lyrics::fromEmbedded(path).isEmpty());
    path = writeFile(dir, "badsync.mp3",
                     QByteArray("ID3\x03\x00\x00\xFF\xFF\xFF\xFF", 10));
    expectTrue("non-syncsafe id3", Lyrics::fromEmbedded(path).isEmpty());
    path = writeFile(dir, "hugeframe.mp3", id3(3,
        QByteArray("USLT") + be32(0x7FFFFFFF) + QByteArray(2, '\0')
        + "short"));
    expectTrue("huge frame", Lyrics::fromEmbedded(path).isEmpty());
    path = writeFile(dir, "trunc.flac",
                     QByteArray("fLaC\x84\xFF\xFF\xFFshort", 13));
    expectTrue("truncated flac", Lyrics::fromEmbedded(path).isEmpty());
    path = writeFile(dir, "trunc.m4a",
                     box("ftyp", "M4A ") + be32(0x7FFFFFFF) + "moov");
    expectTrue("huge mp4 box", Lyrics::fromEmbedded(path).isEmpty());
    path = writeFile(dir, "empty.mp3", QByteArray());
    expectTrue("empty file", Lyrics::fromEmbedded(path).isEmpty());
    // Empty sidecar does not shadow embedded lyrics.
    const QString track5 = writeFile(dir, "track5.mp3", id3(3, frame(
        "USLT", usltBody(3, "", "still here"), 3)));
    writeFile(dir, "track5.lrc", "   \n");
    d = Lyrics::loadForTrack(track5, &source, &sourceName);
    expect("empty sidecar falls through", d.lines.value(0).text,
           "still here");


    // ---- Ogg Vorbis / Opus / Speex / FLAC-in-Ogg --------------------------------------------
    // Comment packet padded past 255 bytes and split one segment per
    // page: reassembly must join it before parsing.
    path = writeFile(dir, "song.ogg", oggVorbis({
        "TITLE=Song",
        QByteArray("DESCRIPTION=") + QByteArray(300, 'x'),
        "LYRICS=[00:01.00]Ogg line\n[00:03.00]Second"}, true));
    d = Lyrics::fromEmbedded(path);
    expectTrue("ogg vorbis synced", d.synced);
    expect("ogg vorbis text", d.lines.value(0).text, "Ogg line");
    path = writeFile(dir, "song.opus", oggOpus({
        "UNSYNCEDLYRICS=Opus line one\nOpus line two"}));
    d = Lyrics::fromEmbedded(path);
    expect("opus lyrics", d.lines.value(0).text, "Opus line one");
    path = writeFile(dir, "bare.ogg", oggVorbis({"TITLE=Only"}));
    expectTrue("ogg no lyrics", Lyrics::fromEmbedded(path).isEmpty());
    // FLAC-in-Ogg + Speex comments (formerly the labelled gap).
    path = writeFile(dir, "song.oga", oggFlac({
        "TITLE=Song", "LYRICS=[00:02.00]Flac ogg line\n[00:04.00]Next"}));
    d = Lyrics::fromEmbedded(path);
    expectTrue("flac-in-ogg synced", d.synced);
    expect("flac-in-ogg text", d.lines.value(0).text, "Flac ogg line");
    path = writeFile(dir, "song.spx", oggSpeex({
        "UNSYNCEDLYRICS=Speex line one\nSpeex line two"}));
    d = Lyrics::fromEmbedded(path);
    expect("speex lyrics", d.lines.value(0).text, "Speex line one");
    // Speex header with no comment packet: honestly empty.
    {
        quint32 seq = 0;
        const QByteArray speex = oggPacketPages(
            9, seq, QByteArray("Speex   ") + QByteArray(72, '\0'));
        path = writeFile(dir, "bare.spx", speex);
        expectTrue("speex no comment", Lyrics::fromEmbedded(path).isEmpty());
    }
    // Corrupt page: segment table claims more than the file holds.
    path = writeFile(dir, "corrupt.ogg",
                     oggPage(1, 0, 0, {255, 255}, "short"));
    expectTrue("corrupt ogg", Lyrics::fromEmbedded(path).isEmpty());

    // ---- WAV ------------------------------------------------------------
    // Embedded ID3 chunk (after an odd-sized data chunk: pad byte).
    {
        const QByteArray id3chunk = wavChunk("id3 ", id3(3, frame(
            "USLT", usltBody(3, "", "Wav id3 line"), 3)));
        path = writeFile(dir, "song.wav", wavFile(
            wavChunk("fmt ", QByteArray(16, '\0'))
            + wavChunk("data", QByteArray(101, '\x55')) + id3chunk));
        d = Lyrics::fromEmbedded(path);
        expect("wav id3 lyrics", d.lines.value(0).text, "Wav id3 line");
    }
    // LIST INFO ILYR fallback; ICMT is a comment, never lyrics.
    path = writeFile(dir, "info.wav", wavFile(
        wavInfo({{"ICMT", "just a comment"},
                 {"ILYR", "Info line one\nInfo line two"}})
        + wavChunk("data", QByteArray(64, '\x55'))));
    d = Lyrics::fromEmbedded(path);
    expect("wav info lyrics", d.lines.value(0).text, "Info line one");
    path = writeFile(dir, "comment.wav", wavFile(
        wavInfo({{"ICMT", "not lyrics"}})));
    expectTrue("wav comment not lyrics",
               Lyrics::fromEmbedded(path).isEmpty());
    // RF64: ds64 carries the real data size; INFO sits after data.
    {
        QByteArray ds64 = le32(0) + le32(0)      // riff size 64
                        + le32(4) + le32(0)      // data size 64 = 4
                        + le32(0) + le32(0) + le32(0);
        QByteArray dataHead = "data" + le32(0xFFFFFFFF)
                            + QByteArray(4, '\x55');
        path = writeFile(dir, "rf64.wav", wavFile(
            wavChunk("ds64", ds64) + dataHead
            + wavInfo({{"ILYR", "Rf64 line"}}), "RF64"));
        d = Lyrics::fromEmbedded(path);
        expect("rf64 info lyrics", d.lines.value(0).text, "Rf64 line");
    }
    // RIFX: big-endian chunk sizes.
    path = writeFile(dir, "rifx.wav", wavFile(
        wavInfo({{"ILYR", "Rifx line"}}, true), "RIFX"));
    d = Lyrics::fromEmbedded(path);
    expect("rifx info lyrics", d.lines.value(0).text, "Rifx line");
    // Truncated chunk size: nothing invented.
    path = writeFile(dir, "trunc.wav",
                     wavFile(QByteArray("LIST") + le32(0x7FFFFFFF)
                             + "INFO"));
    expectTrue("truncated wav", Lyrics::fromEmbedded(path).isEmpty());

    // ---- non-regular intake (security batch426) -------------------
    // A downloaded/shared folder can plant a FIFO (or a symlink to
    // one, or to /dev/zero) where the .lrc sidecar is expected, or
    // as the track itself. Opening a FIFO blocks until a writer
    // appears -- on the GUI thread, on track change -- so only
    // regular files may be opened; embedded lyrics still apply.
    {
        const QString trackFifo = writeFile(dir, "fifo1.mp3", id3(3, frame(
            "USLT", usltBody(3, "", "embedded survives"), 3)));
        expectTrue("fifo sidecar fixture",
                   ::mkfifo(qPrintable(dir.filePath("fifo1.lrc")), 0600) == 0);
        d = Lyrics::loadForTrack(trackFifo, &source, &sourceName);
        expect("fifo sidecar skipped, embedded used",
               d.lines.value(0).text, "embedded survives");
        expect("fifo sidecar source", source, "embedded");
    }
    {
        const QString trackLink = writeFile(dir, "fifo2.mp3", id3(3, frame(
            "USLT", usltBody(3, "", "embedded two"), 3)));
        expectTrue("fifo target fixture",
                   ::mkfifo(qPrintable(dir.filePath("pipe-target")), 0600) == 0);
        expectTrue("symlink sidecar fixture",
                   ::symlink(qPrintable(dir.filePath("pipe-target")),
                             qPrintable(dir.filePath("fifo2.lrc"))) == 0);
        d = Lyrics::loadForTrack(trackLink, &source, &sourceName);
        expect("symlink-to-fifo sidecar skipped",
               d.lines.value(0).text, "embedded two");
    }
    {
        const QString trackZero = writeFile(dir, "zero1.mp3", id3(3, frame(
            "USLT", usltBody(3, "", "embedded zero"), 3)));
        expectTrue("zero symlink fixture",
                   ::symlink("/dev/zero",
                             qPrintable(dir.filePath("zero1.lrc"))) == 0);
        d = Lyrics::loadForTrack(trackZero, &source, &sourceName);
        expect("dev-zero sidecar skipped", d.lines.value(0).text,
               "embedded zero");
    }
    {
        expectTrue("fifo track fixture",
                   ::mkfifo(qPrintable(dir.filePath("fifo-track.mp3")),
                            0600) == 0);
        expectTrue("fifo track embedded empty",
                   Lyrics::fromEmbedded(
                       dir.filePath("fifo-track.mp3")).isEmpty());
        expectTrue("fifo track load empty",
                   Lyrics::loadForTrack(
                       dir.filePath("fifo-track.mp3")).isEmpty());
    }

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
