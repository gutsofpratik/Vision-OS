#pragma once
#include <QString>
#include <QVector>

// Lyrics for the playing track, from the file itself or beside it.
// QtMultimedia has no lyrics metadata key (QMediaMetaData dropped it
// in Qt 6), so embedded lyrics are read here, dependency-free
// (QtCore only) and bounds-checked like the Photos EXIF parser:
//   - sidecar .lrc next to the track (synced or plain), and
//   - embedded: ID3v2 USLT/SYLT (MP3/AAC, sniffed by magic),
//     Vorbis comments (LYRICS / UNSYNCEDLYRICS) in FLAC blocks and
//     Ogg Vorbis/Opus comment packets, the MP4/M4A ©lyr atom, and
//     WAV ID3 chunks (LIST INFO ILYR as fallback).
// Container walking is seek-based: audio data is never read, every
// offset/length is checked, and corrupt tags yield an empty
// document rather than a crash or invented text. Nothing is fetched
// from the network; a track without lyrics stays honestly empty.
namespace Lyrics {

struct Line {
    qint64 timeMs = -1; // -1 when the document is unsynced
    QString text;       // empty synced line = instrumental break
};

struct Document {
    bool synced = false;
    QVector<Line> lines;
    QString title;  // from LRC [ti:] when present
    QString artist; // from LRC [ar:] when present
    bool isEmpty() const { return lines.isEmpty(); }
    // Index of the line being sung at positionMs (last line whose
    // timestamp has passed), or -1 before the first line / unsynced.
    int indexAt(qint64 positionMs) const;
};

// Parse lyric text: LRC (timestamps, [offset:], metadata tags,
// repeated-line timestamps, enhanced <mm:ss.xx> word tags stripped)
// when timestamp tags are present, plain stanza text otherwise.
// Embedded USLT/Vorbis/©lyr values that carry LRC timestamps are
// therefore synced too.
Document parseText(const QString& text);

// "<track>.lrc" / same-basename ".lrc" (and ".LRC") beside the file.
// foundPath, when given, receives the sidecar actually read.
Document fromSidecar(const QString& trackPath,
                     QString* foundPath = nullptr);

// Embedded lyrics sniffed by file magic, not extension.
Document fromEmbedded(const QString& trackPath);

// What the UI shows: synced beats unsynced, and between equals the
// sidecar wins (it is the copy the user can see and edit). source
// receives "sidecar", "embedded" or "" (no lyrics); sourceName the
// sidecar file name when the sidecar was used.
Document loadForTrack(const QString& trackPath,
                      QString* source = nullptr,
                      QString* sourceName = nullptr);

} // namespace Lyrics
