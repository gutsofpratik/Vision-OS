#pragma once
#include <QString>
#include <QStringList>

// Tag editing itself (the long-labelled gap): write the fields
// the library reads -- title / artist / album artist / album /
// genre / composer -- plus date and track number, back into the
// file's own embedded tags.
// Dependency-free QtCore, sniffed by magic like src/tracktags.*,
// and deliberately conservative: a format is only writable when
// the rewrite can preserve everything it does not edit.
//
// Writable:
//   - ID3v2.2 / v2.3 / v2.4 at the start of the file. Non-edited
//     frames (cover art, lyrics, original-release dates, custom
//     TXXX, ...) are
//     copied byte-for-byte; edited frames are rewritten in the
//     tag's own version (UTF-8 for v2.4, UTF-16+BOM for v2.2/v2.3,
//     NUL-separated multi-values). A global unsynchronisation
//     flag is de-stuffed and written back without it (valid, and
//     the logical frame bodies are unchanged); an extended header
//     is dropped (its CRC/padding size would be stale) and a
//     v2.4 footer is not rewritten. When the new tag fits the old
//     tag's space the audio offset does not move. An ID3v1
//     trailer, when present, is updated to match (title/artist/
//     album truncated to its 30 Latin-1 bytes, genre byte only
//     when a single genre names a table entry, year bytes, and
//     the ID3v1.1 track byte when setting it would not truncate
//     a comment) so a cleared
//     field is not refilled from the trailer on the next scan;
//     inspect() gap-fills from the trailer the same way the
//     reader does, so what the sheet shows is what saving keeps.
//   - An untagged MPEG-audio file (valid frame header): a new
//     ID3v2.4 tag is prepended, prefilled from an ID3v1 trailer
//     when one exists.
//   - Native FLAC: the Vorbis-comment block is rewritten in
//     place in the metadata chain (inserted after STREAMINFO
//     when absent). Vendor string, unknown comment entries
//     (LYRICS, DATE, TRACKNUMBER, embedded pictures, ...) and
//     every other metadata block are preserved byte-for-byte;
//     ALBUM_ARTIST / "ALBUM ARTIST" variants are normalised to
//     ALBUMARTIST, and DATE / TRACKNUMBER are edited (a separate
//     TRACKTOTAL / TOTALTRACKS entry is folded into the track
//     value's total on read and written back as "n/total").
//
//   - WAV (plain RIFF/WAVE): the "id3 " chunk is rewritten
//     (inserted before "data" when absent) with the same ID3
//     rules as above (date/track included), LIST INFO
//     INAM/IART/IPRD/ICRD/ITRK (IPRT folded into ITRK)
//     are synced so a
//     cleared field is not refilled from INFO, and every other
//     chunk is preserved byte-for-byte with the RIFF size
//     recomputed. RIFX/RF64 are refused.
//   - Ogg Vorbis / Ogg Opus: the comment packet (packet 2,
//     \x03vorbis / OpusTags; inserted before the setup/audio
//     packet when absent) is rewritten with the same
//     vendor/unknown-entry preservation as FLAC, plus the
//     Vorbis framing byte and any OpusTags trailing padding.
//     Only the pages the comment packet touches are rebuilt
//     (granule 0, correct page CRCs, segments sharing those
//     pages with neighbouring packets kept byte-for-byte);
//     every other page is copied byte-for-byte, with only its
//     sequence number and CRC patched when the comment grew
//     or shrank across a page boundary. Audio/setup packets
//     and all granule positions are preserved. The whole
//     stream is validated first: chained/multiplexed streams
//     (more than one serial, a second BOS, pages after EOS),
//     FLAC-in-Ogg, Speex and other codecs, corrupt pages
//     (bad CRC, broken sequence, continued-flag mismatch) and
//     truncated files (no EOS, incomplete final packet)
//     refuse with the reason.
//
//   - MP4/M4A (iTunes atoms): moov/udta/meta/ilst items
//     ©nam/©ART/aART/©alb/©gen/©wrt/©day are rewritten (one
//     UTF-8 data atom per value, non-data children of an edited
//     item kept) and trkn is rewritten as its binary
//     track/total pair, gnre is synced into ©gen so a cleared
//     genre does not refill from the index, and everything else
//     -- covr, ©lyr, disk, ---- custom items, other meta/udta/moov
//     children, ftyp/free/mdat -- is copied byte-for-byte. A
//     missing udta/meta/ilst chain is created. stco/co64 chunk
//     offsets after moov shift by exactly the moov size delta;
//     fragmented (moof/mvex/sidx/mfra), encrypted (pssh/sinf/
//     enca/encv), external-media (non-self-contained dref),
//     multi-moov/multi-ilst and non-tiling-box files refuse
//     with the reason.
//
// Date and track values: date is "YYYY", "YYYY-MM",
// "YYYY-MM-DD" or that plus a time "THH:MM[:SS]" with an
// optional "Z"/offset (single-digit month/day/hour are
// canonicalised to zero-padded; a real calendar date is
// required). ID3v2.4 writes TDRC, ID3v2.2/v2.3 write
// TYER/TYE + TDAT/TDA (DDMM) + TIME/TIM (HHMM) -- so a date
// carrying seconds or a timezone refuses on those versions
// (and on a WAV id3 chunk of those versions) instead of being
// silently truncated; FLAC/Ogg write DATE, MP4 writes ©day.
// Track is "n", "n/total" or "/total" (1..65535, n <= total):
// ID3 TRCK/TRK, FLAC/Ogg TRACKNUMBER, MP4 trkn, WAV ITRK.
// A date/track already in the file that does not parse (a
// vinyl "A1", a free-text year) is shown verbatim and kept
// byte-for-byte when a save leaves it untouched -- only a
// newly entered invalid value refuses.
//
// Not writable, refused with the reason stated (never a silent
// no-op): a corrupt/truncated tag, an unrecognised frame or a
// compressed/encrypted edited frame refuses rather than
// dropping data it cannot account for.
//
// Writes are atomic (QSaveFile: temp file in the same folder,
// renamed over the original on commit; original permissions are
// carried over, a symlink edits its target). inspect() reports
// the file size + mtime it read; write() can require them, so a
// file changed on disk between opening the sheet and saving is
// refused instead of overwritten. After committing, the file is
// re-read and the fields compared -- success means the tags on
// disk are the tags that were asked for.
namespace TagEditor {

struct Fields {
    QString title;            // "" = remove the tag
    QStringList artists;      // empty = remove
    QStringList albumArtists;
    QString album;
    QStringList genres;
    QStringList composers;
    QString date;  // canonical date/datetime, raw when the
                   // file's own value does not parse, "" = remove
    QString track; // "n", "n/total", "/total", raw as above
    bool operator==(const Fields& other) const {
        return title == other.title && artists == other.artists
            && albumArtists == other.albumArtists
            && album == other.album && genres == other.genres
            && composers == other.composers
            && date == other.date && track == other.track;
    }
    bool operator!=(const Fields& other) const {
        return !(*this == other);
    }
};

struct Info {
    bool supported = false;
    QString format; // "ID3v2.3", "FLAC Vorbis comment", ...
    QString reason; // why not, when unsupported
    Fields fields;  // current embedded values (supported only)
    qint64 size = -1;
    qint64 mtimeMs = -1;
};

struct Result {
    bool ok = false;
    QString error;  // stated verbatim in the sheet when !ok
    QString format; // format actually written, when ok
};

// What the sheet shows: supported/format/reason + current values.
Info inspect(const QString& path);

// Write `fields` (normalised first: whitespace collapsed, values
// deduped, genre refs like "(17)"/"17" resolved to names -- the
// reader would display the name anyway). Empty fields remove
// their tags. When expectedSize/expectedMtimeMs are >= 0 the
// file must still match them or the write refuses.
Result write(const QString& path, const Fields& fields,
             qint64 expectedSize = -1, qint64 expectedMtimeMs = -1);

// Sheet text <-> multi-value fields: "A; B" (semicolon, so names
// containing commas survive). joinValues is splitValues' inverse
// for normalised values.
QStringList splitValues(const QString& text);
QString joinValues(const QStringList& values);

// The normalisation write() applies (exposed for the harness and
// for the backend's unchanged-check).
Fields normalize(const Fields& fields);

} // namespace TagEditor
