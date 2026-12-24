// Batch378: radio identity must never enter Previous history, and
// leaving a station for a local track must keep the local track
// played before the station reachable via Previous. Real
// MusicBackend, temp HOME/XDG (runner), no audio device needed:
// currentPath still becomes the track/station on the honest
// no-output path, so transport identity is fully exercised.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <cstdio>

static int checks = 0;
static int failures = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; \
    std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static QString makeTrack(const QString& dir, const QString& name) {
    const QString path = dir + QLatin1Char('/') + name;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write("not really audio");
    return path;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-music"));
    const QString dir = QDir::tempPath()
        + QStringLiteral("/glass-music-radio-history-test");
    QDir().mkpath(dir);
    const QString a = makeTrack(dir, QStringLiteral("a.mp3"));
    const QString b = makeTrack(dir, QStringLiteral("b.mp3"));

    {   // Local -> station -> local: Previous returns to the local
        // track before the station, never to a "radio:<id>" file.
        MusicBackend m;
        m.playTrack(a, {});
        CHECK(m.currentPath() == a);
        m.playRadio(QStringLiteral("kexp"));
        CHECK(m.isRadio());
        CHECK(m.currentPath() == QStringLiteral("radio:kexp"));
        m.playTrack(b, {});
        CHECK(!m.isRadio());
        CHECK(m.currentPath() == b);
        m.previous();
        CHECK(m.currentPath() == a);
        CHECK(!m.currentPath().startsWith(QStringLiteral("radio:")));
        CHECK(!m.playbackError().contains(
            QStringLiteral("no longer exists")));
        // Again: no station identity resurfaces from history.
        m.previous();
        CHECK(!m.currentPath().startsWith(QStringLiteral("radio:")));
        CHECK(!m.playbackError().contains(
            QStringLiteral("radio:")));
    }
    {   // Station switch keeps the same pre-radio local track.
        MusicBackend m;
        m.playTrack(a, {});
        m.playRadio(QStringLiteral("kexp"));
        m.playRadio(QStringLiteral("wnyc"));
        CHECK(m.currentPath() == QStringLiteral("radio:wnyc"));
        m.playTrack(b, {});
        m.previous();
        CHECK(m.currentPath() == a);
    }
    {   // Plain local -> local Previous (regression).
        MusicBackend m;
        m.playTrack(a, {});
        m.playTrack(b, {});
        m.previous();
        CHECK(m.currentPath() == a);
    }
    {   // Context Previous with no history (regression).
        MusicBackend m;
        m.playTrack(b, {a, b});
        m.previous();
        CHECK(m.currentPath() == a);
    }
    {   // Missing target becomes current with an honest error;
        // Previous still returns to the track before it.
        MusicBackend m;
        m.playTrack(a, {});
        m.playTrack(dir + QStringLiteral("/gone.mp3"), {});
        CHECK(m.playbackError().contains(
            QStringLiteral("no longer exists")));
        m.previous();
        CHECK(m.currentPath() == a);
    }

    std::printf("%s (%d checks, %d failures)\n",
                failures ? "FAIL" : "ALL PASS", checks, failures);
    return failures ? 1 : 0;
}
