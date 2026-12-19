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
    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
