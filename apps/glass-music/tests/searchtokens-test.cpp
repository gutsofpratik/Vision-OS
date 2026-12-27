// Batch889: Music search matched the whole query as one substring
// of a single field, so a cross-field query -- artist + album
// ("beatles abbey"), title + artist ("come beatles"), album +
// title in any order -- found nothing even though one track carries
// every word. Real MusicBackend over a seeded temp ~/Music (runner
// sets HOME/XDG): untagged files take artist/title from the
// "Artist - Title" filename and album from the folder, exactly as
// the library scan presents them.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <cstdio>

static int checks = 0;
static int failures = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; \
    std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static bool makeTrack(const QString& path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write("not really audio") > 0;
}

static int hits(MusicBackend& m, const QString& q, bool fav = false) {
    return int(m.search(q, fav).size());
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-music"));
    const QString music = QDir::homePath() + QStringLiteral("/Music");
    const QString come = music
        + QStringLiteral("/Abbey Road/The Beatles - Come Together.mp3");
    const QString money = music
        + QStringLiteral("/Dark Side/Pink Floyd - Money.mp3");
    // Backend batch1173 (musicfold1173): accented artist/title/
    // album, a curly-apostrophe album, and a Hindi title whose
    // vowel sign is part of the word.
    const QString cafe = music + QStringLiteral(
        "/Renaissance/Beyonc\u00e9 - Caf\u00e9.mp3");
    const QString joga = music + QStringLiteral(
        "/Don\u2019t Stop/Bj\u00f6rk - J\u00f3ga.mp3");
    const QString kitab = music + QStringLiteral(
        "/Hindi/\u0915\u093f\u0924\u093e\u092c - "
        "\u0915\u0939\u093e\u0928\u0940.mp3");
    CHECK(makeTrack(come));
    CHECK(makeTrack(money));
    CHECK(makeTrack(cafe));
    CHECK(makeTrack(joga));
    CHECK(makeTrack(kitab));

    MusicBackend m;
    QElapsedTimer wait;
    wait.start();
    while ((!m.libraryLoaded() || m.scanning()) && wait.elapsed() < 15000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK(m.libraryLoaded());
    CHECK(m.tracks().size() == 5);

    // Single-word and exact-phrase behaviour is unchanged.
    CHECK(hits(m, QStringLiteral("beatles")) == 1);
    CHECK(hits(m, QStringLiteral("come together")) == 1);
    CHECK(hits(m, QStringLiteral("abbey road")) == 1);
    CHECK(hits(m, QStringLiteral("")) == 5);
    CHECK(hits(m, QStringLiteral("xyzzy")) == 0);

    // Batch889: every word may live in a different field, any order.
    CHECK(hits(m, QStringLiteral("beatles abbey")) == 1);
    CHECK(hits(m, QStringLiteral("abbey beatles")) == 1);
    CHECK(hits(m, QStringLiteral("come beatles")) == 1);
    CHECK(hits(m, QStringLiteral("road together")) == 1);
    CHECK(hits(m, QStringLiteral("floyd money")) == 1);
    CHECK(hits(m, QStringLiteral("  beatles\t abbey  ")) == 1);
    CHECK(hits(m, QStringLiteral("beat")) == 1);

    // AND, not OR: one unmatched word still excludes the track,
    // and words split across two different tracks never combine.
    CHECK(hits(m, QStringLiteral("beatles xyzzy")) == 0);
    CHECK(hits(m, QStringLiteral("beatles money")) == 0);
    CHECK(hits(m, QStringLiteral("floyd abbey")) == 0);

    // Backend batch1173 (musicfold1173): search was diacritic-
    // blind -- a keyboard query never found an accented artist,
    // title or album, a composed query missed a decomposed
    // spelling (and vice versa), and ASCII "don't" never found
    // the curly-apostrophe album. Fold both sides; a Hindi
    // vowel sign is part of the word and must not fold away,
    // and a marks-only query matches nothing, never everything.
    CHECK(hits(m, QStringLiteral("beyonce")) == 1);
    CHECK(hits(m, QStringLiteral("cafe")) == 1);
    CHECK(hits(m, QStringLiteral("beyonce cafe")) == 1);
    CHECK(hits(m, QStringLiteral("bjork")) == 1);
    CHECK(hits(m, QStringLiteral("joga")) == 1);
    CHECK(hits(m, QStringLiteral("don't")) == 1);
    CHECK(hits(m, QStringLiteral("beyonce\u0301")) == 1);
    CHECK(hits(m, QStringLiteral("BEYONC\u00c9")) == 1);
    CHECK(hits(m, QStringLiteral("\u0915\u0924")) == 0);
    CHECK(hits(m, QStringLiteral(
              "\u0915\u093f\u0924\u093e\u092c")) == 1);
    CHECK(hits(m, QStringLiteral("\u0301")) == 0);

    // Favourites-only still composes with the token match.
    CHECK(hits(m, QStringLiteral("beatles abbey"), true) == 0);
    m.toggleFavourite(come);
    CHECK(hits(m, QStringLiteral("beatles abbey"), true) == 1);
    CHECK(hits(m, QStringLiteral("floyd money"), true) == 0);

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
