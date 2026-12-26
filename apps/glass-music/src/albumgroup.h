#pragma once
#include <QString>

// Album grouping (macOS Music grammar): an album is its name
// PLUS its album artist, so two different artists' "Greatest
// Hits" are two albums, while a compilation whose tracks carry
// different artists but one album artist ("Various Artists",
// TPE2 / ALBUMARTIST / aART) stays one album. The backend
// resolves each track's album artist from its tags (falling back
// to the track artist when no album-artist tag exists, so
// untagged albums group exactly as they did by artist) and the
// QML derivations group by this key through a backend bridge --
// one definition of what makes two tracks the same album.
// Pure QtCore so tests/albumgroup-test.cpp can prove it.
namespace AlbumGroup {

// Case- and whitespace-insensitive identity for one album:
// "Greatest Hits" by "ABBA" and " greatest  hits " by "abba"
// are the same album; the same title by another album artist
// is not. The separator cannot appear in a simplified string's
// words joined by single spaces, so ("A B", "C") and
// ("A", "B C") never collide.
//
// Identity must also be canonically equivalent, not just
// lowercased: taggers disagree on composed (NFC) vs decomposed
// (NFD, the macOS-origin form) accents, and plain toLower
// leaves sharp s, the ff ligature and final sigma unfolded, so
// one album's tracks split into two albums. Normalise to NFC
// and case-fold (the identity folding the rest of the codebase
// uses), then NFC again since folding can itself produce
// decomposed sequences. Qt's toCaseFolded is simple (1:1)
// folding, so the full-fold expansions it misses -- sharp s to
// "ss", dotted capital I to i + combining dot (which toLower
// did produce; folding must not regress it), Latin/Armenian
// ligatures to their letters -- are applied explicitly. Real
// distinctions survive: accented vs unaccented still differ.
inline QString fold(const QString& text) {
    QString folded = text.simplified()
        .normalized(QString::NormalizationForm_C)
        .toCaseFolded();
    static const struct { char16_t from; const char16_t* to; }
    kExpansions[] = {
        {0x00df, u"ss"},        // sharp s
        {0x0130, u"i\u0307"},   // dotted capital I
        {0xfb00, u"ff"}, {0xfb01, u"fi"}, {0xfb02, u"fl"},
        {0xfb03, u"ffi"}, {0xfb04, u"ffl"},
        {0xfb05, u"st"}, {0xfb06, u"st"},
        {0xfb13, u"\u0574\u0576"}, {0xfb14, u"\u0574\u0565"},
        {0xfb15, u"\u0574\u056b"}, {0xfb16, u"\u057e\u0576"},
        {0xfb17, u"\u0574\u056d"},
    };
    for (const auto& e : kExpansions)
        folded.replace(QChar(e.from), QString::fromUtf16(e.to));
    return folded.normalized(QString::NormalizationForm_C);
}

inline QString key(const QString& album, const QString& albumArtist) {
    return fold(album) + QChar(0x1f) + fold(albumArtist);
}

} // namespace AlbumGroup
