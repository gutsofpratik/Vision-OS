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
inline QString key(const QString& album, const QString& albumArtist) {
    return album.simplified().toLower() + QChar(0x1f)
        + albumArtist.simplified().toLower();
}

} // namespace AlbumGroup
