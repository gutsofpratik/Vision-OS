// Radio station catalogue rules (src/radiostations.h): real https
// streams only, unique stable ids, fallback order, radio identity
// in currentPath, known connection states. Plain asserts, no QtTest.
#include "radiostations.h"
#include <QSet>
#include <cstdio>

static int checks = 0;
static int failures = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; \
    std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
    using namespace RadioStations;
    const QVector<Station>& all = catalog();
    CHECK(all.size() >= 12);
    CHECK(&catalog() == &all); // stable catalogue, no rebuild per call

    QSet<QString> ids, names, urls;
    for (const Station& s : all) {
        CHECK(!s.id.isEmpty());
        CHECK(s.id == s.id.toLower());
        CHECK(!s.id.contains(QLatin1Char(' ')));
        CHECK(!ids.contains(s.id)); ids.insert(s.id);
        CHECK(!s.name.trimmed().isEmpty());
        CHECK(!names.contains(s.name)); names.insert(s.name);
        CHECK(!s.genre.trimmed().isEmpty());
        CHECK(s.description.trimmed().size() >= 20);
        CHECK(!s.urls.isEmpty());
        for (const QString& u : s.urls) {
            CHECK(isStreamUrl(u));
            CHECK(u.startsWith(QStringLiteral("https://")));
            CHECK(!urls.contains(u)); urls.insert(u);
        }
        // Fallback walk visits every URL once, then unavailable.
        int at = 0, visited = 1;
        while ((at = nextUrlIndex(s, at)) >= 0) ++visited;
        CHECK(visited == s.urls.size());
        CHECK(nextUrlIndex(s, s.urls.size() - 1) == -1);
        CHECK(nextUrlIndex(s, s.urls.size()) == -1);
        // Identity round-trips through currentPath form.
        CHECK(isRadioPath(pathFor(s.id)));
        CHECK(idFromPath(pathFor(s.id)) == s.id);
        CHECK(find(s.id) == &s);
    }

    // Known stations the Radio shelf promises.
    CHECK(find(QStringLiteral("radio-paradise")) != nullptr);
    CHECK(find(QStringLiteral("kexp")) != nullptr);
    CHECK(find(QStringLiteral("wnyc")) != nullptr);
    CHECK(find(QStringLiteral("soma-groove-salad")) != nullptr);
    CHECK(find(QStringLiteral("soma-groove-salad"))->urls.size() >= 2);
    CHECK(find(QStringLiteral("no-such-station")) == nullptr);
    CHECK(find(QString()) == nullptr);

    // Stream URL gate: https + host only, no credentials/local files.
    CHECK(isStreamUrl(QStringLiteral("https://example.com/stream.mp3")));
    CHECK(!isStreamUrl(QStringLiteral("http://example.com/stream.mp3")));
    CHECK(!isStreamUrl(QStringLiteral("file:///etc/passwd")));
    CHECK(!isStreamUrl(QStringLiteral("https:///no-host")));
    CHECK(!isStreamUrl(QStringLiteral("https://user:pass@example.com/s")));
    CHECK(!isStreamUrl(QString()));
    CHECK(!isStreamUrl(QStringLiteral("not a url")));

    // Local paths are never radio identity, even radio-looking ones.
    CHECK(!isRadioPath(QStringLiteral("/home/user/Music/radio:song.mp3")));
    CHECK(!isRadioPath(QStringLiteral("radio:no-such-station")));
    CHECK(!isRadioPath(QStringLiteral("radio:")));
    CHECK(!isRadioPath(QString()));
    CHECK(idFromPath(QStringLiteral("/tmp/a.mp3")).isEmpty());

    // Only the five honest states exist.
    for (const char* s : {"idle", "connecting", "playing",
                          "stopped", "unavailable"})
        CHECK(isKnownState(QString::fromLatin1(s)));
    CHECK(!isKnownState(QStringLiteral("buffering-ish")));
    CHECK(!isKnownState(QString()));

    std::printf("radiostations: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
