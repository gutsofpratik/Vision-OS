// Harness: album grouping identity (src/albumgroup.h) -- an
// album is name + album artist, case/whitespace-insensitive,
// so same-named albums by different artists stay apart and a
// compilation under one album artist stays together.
#include "albumgroup.h"
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main() {
    using AlbumGroup::key;
    check(key("Greatest Hits", "ABBA")
              == key(" greatest  hits ", "abba"),
          "case + whitespace variants are one album");
    check(key("Greatest Hits", "ABBA")
              != key("Greatest Hits", "Queen"),
          "same title, different album artist: two albums");
    check(key("Now That's Music", "Various Artists")
              == key("Now That's Music", "various artists"),
          "compilation under one album artist stays together");
    check(key("A B", "C") != key("A", "B C"),
          "separator prevents word-boundary collisions");
    check(key("Music", "Unknown Artist")
              != key("Music", "Someone"),
          "untagged folder album groups by fallback artist");
    check(key("", "") == key("  ", " "),
          "empty facts still produce a stable key");
    // Canonically equivalent tags are one album: taggers disagree
    // on composed (NFC, e-acute as one code point) vs decomposed
    // (NFD, e + combining acute -- the macOS-origin form), and
    // toLower alone left them as different keys, splitting one
    // album into two. Same for full case folding: sharp s folds
    // to "ss", the ff ligature to "ff", final sigma to sigma --
    // none of which plain lowercasing equates.
    check(key(QString::fromUtf16(u"Caf\u00e9 del Mar"),
              QString::fromUtf16(u"Beyonc\u00e9"))
              == key(QString::fromUtf16(u"Cafe\u0301 del Mar"),
                     QString::fromUtf16(u"Beyonce\u0301")),
          "NFC vs NFD tags are one album");
    check(key(QString::fromUtf16(u"STRASSE"),
              QString::fromUtf16(u"Stra\u00dfe"))
              == key(QString::fromUtf16(u"Stra\u00dfe"),
                     QString::fromUtf16(u"STRASSE")),
          "sharp s folds to ss in title and artist");
    check(key(QString::fromUtf16(u"E\ufb00ect"), "X")
              == key("Effect", "x"),
          "ff ligature folds to ff");
    check(key(QString::fromUtf16(u"\u039f\u0394\u039f\u03a3"), "X")
              == key(QString::fromUtf16(u"\u03bf\u03b4\u03bf\u03c2"),
                     "x"),
          "final sigma folds to sigma");
    check(key(QString::fromUtf16(u"\u0130stanbul"), "X")
              == key(QString::fromUtf16(u"i\u0307stanbul"), "x"),
          "dotted capital I folds to i + combining dot");
    // Folding must not erase real distinctions.
    check(key(QString::fromUtf16(u"Caf\u00e9"), "X")
              != key("Cafe", "X"),
          "accented vs unaccented stays two albums");
    check(key(QString::fromUtf16(u"Stra\u00dfe"), "X")
              != key("Strase", "X"),
          "sharp s is ss, not a single s");
    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
