#pragma once
#include <QString>
#include <QStringList>

// Title/artist/album + genre/composer from the file's own embedded
// tags, read during the library scan so library rows, Albums and
// Artists group real data instead of filename/folder guesses.
// QtMultimedia only reports tags for the playing track, so — like
// src/lyrics.* — this is a dependency-free QtCore parser, sniffed by
// magic, not extension:
//   - ID3v2 TIT2/TPE1/TPE2/TALB/TCON/TCOM (v2.2 TT2/TP1/TP2/TAL/
//     TCO/TCM; all text encodings; ID3v1 numeric genre refs "(17)",
//     refinements "(17)Alt Rock", (RX)/(CR)), with an ID3v1 trailer
//     (title/artist/album/genre) filling whichever field is missing,
//   - Vorbis comments (TITLE / ARTIST / ALBUMARTIST / ALBUM / GENRE /
//     COMPOSER, repeated entries) in FLAC blocks and Ogg Vorbis/Opus
//     comment packets,
//   - MP4/M4A ©nam / ©ART / aART / ©alb, ©gen (text) / gnre (ID3v1
//     index) and ©wrt,
//   - WAV ID3 chunks, LIST INFO INAM/IART/IPRD/IGNR/ICOM/IMUS
//     filling gaps.
// Container walking is seek-based: audio and cover art are never read,
// only the wanted frame/box bodies (capped), and every offset/length
// is bounds-checked — a corrupt tag yields no values rather than a
// crash or invented text, so the caller falls back to the filename/
// folder facts per field (resolveDisplay). FLAC-in-Ogg and Speex
// comments are not read; such tracks simply carry no tags here.
namespace TrackTags {

struct Tags {
    QString title;          // first non-empty value; "" when absent
    QStringList artists;    // individual values, deduped, tag casing
    QStringList albumArtists; // TPE2 / ALBUMARTIST / aART, as above
    QString album;          // first non-empty value; "" when absent
    QStringList genres;     // individual values, deduped, tag casing
    QStringList composers;  // individual values, deduped, tag casing
    bool isEmpty() const {
        return title.isEmpty() && artists.isEmpty()
            && albumArtists.isEmpty() && album.isEmpty()
            && genres.isEmpty() && composers.isEmpty();
    }
};

// What a library row shows: each field from the tags when present,
// otherwise the caller's filename/folder fallback for that field
// alone — a title-only tag never discards a filename artist. The
// artist is the tagged artist(s) joined ", ", else the album
// artist(s) (real tag data, better than a folder guess on
// compilations that only carry TPE2/ALBUMARTIST/aART), else the
// fallback. albumArtist is the grouping artist (src/albumgroup.h):
// the tagged album artist(s) when present, else the resolved
// artist -- so a compilation stays one album under "Various
// Artists" while an ordinary album groups under its artist.
// Empty/whitespace tag values count as absent (the parser
// already drops them).
struct Display {
    QString title;
    QString artist;
    QString albumArtist;
    QString album;
};
Display resolveDisplay(const Tags& tags, const QString& fallbackTitle,
                       const QString& fallbackArtist,
                       const QString& fallbackAlbum);

// Embedded tags for one file; empty when untagged/unknown/corrupt.
Tags fromEmbedded(const QString& trackPath);

// ID3v1 genre table (incl. Winamp extensions), "" when out of range.
QString genreNameForId(int id);

// One raw TCON/©gen value -> display genres: "(17)" -> {"Rock"},
// "(17)Alt Rock" -> {"Alt Rock"} (the refinement is the genre),
// "(RX)" -> {"Remix"}, "17" -> {"Rock"}, anything else verbatim.
QStringList parseGenreValue(const QString& raw);

} // namespace TrackTags
