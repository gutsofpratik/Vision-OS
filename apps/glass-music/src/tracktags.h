#pragma once
#include <QStringList>

// Genre + composer from the file's own embedded tags, read during the
// library scan so the Genres / Composers views group real data.
// QtMultimedia only reports tags for the playing track, so — like
// src/lyrics.* — this is a dependency-free QtCore parser, sniffed by
// magic, not extension:
//   - ID3v2 TCON/TCOM (v2.2 TCO/TCM; all text encodings; ID3v1
//     numeric genre refs "(17)", refinements "(17)Alt Rock", (RX)/(CR)),
//     with an ID3v1 trailer genre as fallback,
//   - Vorbis comments (GENRE / COMPOSER, repeated entries) in FLAC
//     blocks and Ogg Vorbis/Opus comment packets,
//   - MP4/M4A ©gen (text) / gnre (ID3v1 index) and ©wrt,
//   - WAV ID3 chunks, LIST INFO IGNR/ICOM/IMUS filling gaps.
// Container walking is seek-based: audio and cover art are never read,
// only the wanted frame/box bodies (capped), and every offset/length
// is bounds-checked — a corrupt tag yields no values rather than a
// crash or invented text. FLAC-in-Ogg and Speex comments are not
// read; such tracks simply have no genre/composer and stay out of
// those views.
namespace TrackTags {

struct Tags {
    QStringList genres;    // individual values, deduped, tag casing
    QStringList composers; // individual values, deduped, tag casing
    bool isEmpty() const { return genres.isEmpty() && composers.isEmpty(); }
};

// Embedded genre/composer for one file; empty when untagged/unknown.
Tags fromEmbedded(const QString& trackPath);

// ID3v1 genre table (incl. Winamp extensions), "" when out of range.
QString genreNameForId(int id);

// One raw TCON/©gen value -> display genres: "(17)" -> {"Rock"},
// "(17)Alt Rock" -> {"Alt Rock"} (the refinement is the genre),
// "(RX)" -> {"Remix"}, "17" -> {"Rock"}, anything else verbatim.
QStringList parseGenreValue(const QString& raw);

} // namespace TrackTags
