// Security batch381: PodcastsBackend::load() QFile-opened and
// readAll()ed subscriptions.json in the constructor with no
// regular-file or size bound. A planted FIFO (or a symlink to
// one / to /dev/zero) hung Podcasts on open forever; a huge
// store streamed whole into memory. Oversize/non-regular store
// must be refused promptly (no subscriptions, app opens), a
// normal store still loads exactly.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(
        QStringLiteral("glass-podcasts-test381"));
    const QString phase = argc > 1 ? QString::fromUtf8(argv[1])
                                   : QStringLiteral("normal");
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/subscriptions.json");
    QFile::remove(path);

    if (phase == QStringLiteral("normal")) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return 2;
        f.write("[{\"url\":\"https://example.com/a.xml\","
                "\"title\":\"Alpha\"},"
                "{\"url\":\"https://example.com/b.xml\","
                "\"title\":\"Beta\"}]");
        f.close();
        PodcastsBackend b;
        check(b.subscriptions().size() == 2,
              "batch381 normal store loads both subscriptions");
        check(b.subscriptions().size() == 2
                  && b.subscriptions().at(0).toMap()
                             .value(QStringLiteral("title")).toString()
                         == QStringLiteral("Alpha"),
              "batch381 normal store title exact");
    } else if (phase == QStringLiteral("oversize")) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return 2;
        f.write("[{\"url\":\"https://example.com/a.xml\","
                "\"title\":\"Alpha\"}]");
        f.write(QByteArray(2 * 1024 * 1024, ' ')); // JSON whitespace
        f.close();
        PodcastsBackend b;
        check(b.subscriptions().isEmpty(),
              "batch381 oversize store refused whole, app opens");
    } else if (phase == QStringLiteral("fifo")) {
        if (::mkfifo(path.toUtf8().constData(), 0600) != 0) return 2;
        PodcastsBackend b; // red: blocks here forever
        check(b.subscriptions().isEmpty(),
              "batch381 FIFO store skipped promptly, app opens");
    } else if (phase == QStringLiteral("zero")) {
        if (::symlink("/dev/zero", path.toUtf8().constData()) != 0)
            return 2;
        PodcastsBackend b; // red: readAll() never returns
        check(b.subscriptions().isEmpty(),
              "batch381 /dev/zero symlink store skipped promptly");
    } else {
        return 2;
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
