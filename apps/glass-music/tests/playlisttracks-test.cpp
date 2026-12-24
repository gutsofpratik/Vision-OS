// Playlist resolution must stay linear: a capped library holds
// 5,000 tracks and a stored playlist up to 10,000 paths, and
// QML re-evaluates viewTracks() on the GUI thread. The old
// paths x tracks nested scan (with a QVariantMap copy per pair)
// froze Music opening a large playlist. Semantics are pinned
// exactly: playlist order, path order, duplicate track rows for
// one path, duplicate paths, unknown paths skipped, other
// playlists ignored.
#include "playlisttracks.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
static QVariantMap track(const QString& path, const QString& title) {
    return {{QStringLiteral("path"), path},
            {QStringLiteral("title"), title}};
}
static QStringList titles(const QVariantList& rows) {
    QStringList out;
    for (const QVariant& v : rows)
        out << v.toMap().value(QStringLiteral("title")).toString();
    return out;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QVariantList tracks = {
        track(QStringLiteral("/m/a.mp3"), QStringLiteral("A")),
        track(QStringLiteral("/m/b.mp3"), QStringLiteral("B")),
        // Duplicate row for one path: old scan appended both.
        track(QStringLiteral("/m/a.mp3"), QStringLiteral("A2")),
        track(QStringLiteral("/m/c.mp3"), QStringLiteral("C")),
        QVariantMap{{QStringLiteral("title"), QStringLiteral("NoPath")}},
    };
    const QVariantList playlists = {
        QVariantMap{{QStringLiteral("name"), QStringLiteral("Other")},
                    {QStringLiteral("paths"),
                     QStringList{QStringLiteral("/m/c.mp3")}}},
        QVariantMap{{QStringLiteral("name"), QStringLiteral("Mix")},
                    {QStringLiteral("paths"),
                     QStringList{QStringLiteral("/m/b.mp3"),
                                 QStringLiteral("/m/gone.mp3"),
                                 QStringLiteral("/m/a.mp3"),
                                 QStringLiteral("/m/b.mp3")}}},
        // Same name again (loadPlaylists dedupes, but resolution
        // historically appended every match): keep appending.
        QVariantMap{{QStringLiteral("name"), QStringLiteral("Mix")},
                    {QStringLiteral("paths"),
                     QStringList{QStringLiteral("/m/c.mp3")}}},
    };
    check(titles(PlaylistTracks::resolve(playlists, tracks,
                                         QStringLiteral("Mix")))
              == QStringList({QStringLiteral("B"), QStringLiteral("A"),
                              QStringLiteral("A2"), QStringLiteral("B"),
                              QStringLiteral("C")}),
          "order/duplicates/unknown/other-playlist semantics exact");
    check(PlaylistTracks::resolve(playlists, tracks,
                                  QStringLiteral("Nope")).isEmpty(),
          "unknown playlist empty");
    check(PlaylistTracks::resolve({}, tracks, QStringLiteral("Mix"))
              .isEmpty(),
          "no playlists empty");
    check(PlaylistTracks::resolve(playlists, {}, QStringLiteral("Mix"))
              .isEmpty(),
          "no tracks empty");

    // Scale: 5,000 tracks (library cap) x 10,000 paths (stored
    // playlist cap), paths in reverse order so a nested scan
    // walks nearly the whole library for every path.
    QVariantList bigTracks;
    for (int i = 0; i < 5000; ++i)
        bigTracks << track(QStringLiteral("/m/%1.mp3").arg(i),
                           QString::number(i));
    QStringList bigPaths;
    for (int i = 0; i < 10000; ++i)
        bigPaths << QStringLiteral("/m/%1.mp3").arg(4999 - (i % 5000));
    const QVariantList bigPlaylists = {QVariantMap{
        {QStringLiteral("name"), QStringLiteral("Big")},
        {QStringLiteral("paths"), bigPaths}}};
    QElapsedTimer timer;
    timer.start();
    const QVariantList big = PlaylistTracks::resolve(
        bigPlaylists, bigTracks, QStringLiteral("Big"));
    const qint64 ms = timer.elapsed();
    std::printf("big resolve: %lld rows in %lld ms\n",
                (long long)big.size(), (long long)ms);
    check(big.size() == 10000, "big playlist resolves every path");
    check(big.first().toMap().value(QStringLiteral("title")).toString()
                  == QStringLiteral("4999")
              && big.last().toMap().value(QStringLiteral("title"))
                         .toString() == QStringLiteral("0"),
          "big playlist order exact");
    check(ms < 1000, "big resolve under 1000 ms (linear, not quadratic)");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
