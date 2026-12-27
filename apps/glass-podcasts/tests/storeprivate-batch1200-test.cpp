// Security batch1200: subscriptions.json holds every subscribed
// feed URL -- private/paid feeds carry access tokens in the URL
// -- plus titles. load() was bounded in batch381, but save()
// still opened a bare QFile WriteOnly: the store landed
// default-umask 0644 (other local accounts can read tokenized
// feed URLs wherever home is traversable), a loose pre-existing
// store stayed loose, a planted symlink at the store path was
// truncated/written through (target outside AppData clobbered),
// and a planted FIFO blocked unsubscribe/subscribe-save forever
// on open. The store must land regular 0600, symlink targets
// byte-exact, FIFO entries replaced not blocked on.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QVariantMap>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, total = 0;
static void check(bool ok, const char* label) {
    ++total;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& p, const QByteArray& b, mode_t m) {
    QFile f(p);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (f.write(b) != b.size()) return false;
    f.close();
    return ::chmod(p.toUtf8().constData(), m) == 0;
}
static QByteArray readFile(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static mode_t modeOf(const QString& p) {
    struct stat st {};
    return ::stat(p.toUtf8().constData(), &st) == 0
        ? (st.st_mode & 0777) : mode_t(0);
}
static const char* kSeed =
    "[{\"url\":\"https://example.com/private.xml?token=SECRET1\","
    "\"title\":\"Alpha\"},"
    "{\"url\":\"https://example.com/b.xml\",\"title\":\"Beta\"}]";

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(
        QStringLiteral("glass-podcasts-test1200"));
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/subscriptions.json");

    // Loose pre-existing store: save must tighten to 0600 and
    // keep the surviving subscription exact.
    QFile::remove(path);
    check(writeFile(path, kSeed, 0644), "batch1200 seed loose store");
    {
        PodcastsBackend b;
        check(b.subscriptions().size() == 2, "batch1200 seed loads");
        b.unsubscribe(QStringLiteral("https://example.com/b.xml"));
        check(b.error().isEmpty(), "batch1200 save no error");
    }
    check(modeOf(path) == 0600, "batch1200 store tightened to 0600");
    check(!QFileInfo(path).isSymLink()
              && QFileInfo(path).isFile(),
          "batch1200 store is a regular file");
    check(readFile(path).contains("token=SECRET1")
              && !readFile(path).contains("b.xml"),
          "batch1200 surviving subscription exact");
    {
        PodcastsBackend b;
        check(b.subscriptions().size() == 1,
              "batch1200 reload sees one subscription");
    }

    // Planted symlink: save must not write through to the target.
    const QString target = dir + QStringLiteral("/victim.txt");
    check(writeFile(target, "VICTIM-BYTES", 0644),
          "batch1200 seed symlink target");
    QFile::remove(path);
    check(::symlink(target.toUtf8().constData(),
                    path.toUtf8().constData()) == 0,
          "batch1200 plant symlink store");
    // Load reads the victim (not JSON -> no subs, damaged-store
    // error); seed subs via a second construction is impossible,
    // so instead point the symlink at a real store copy.
    QFile::remove(path);
    const QString realStore = dir + QStringLiteral("/real-store.json");
    check(writeFile(realStore, kSeed, 0644), "batch1200 seed real store");
    check(::symlink(realStore.toUtf8().constData(),
                    path.toUtf8().constData()) == 0,
          "batch1200 symlink to real store");
    {
        PodcastsBackend b;
        check(b.subscriptions().size() == 2,
              "batch1200 symlinked store loads");
        b.unsubscribe(QStringLiteral("https://example.com/b.xml"));
    }
    check(readFile(realStore) == QByteArray(kSeed),
          "batch1200 symlink target byte-exact");
    check(!QFileInfo(path).isSymLink() && modeOf(path) == 0600,
          "batch1200 store replaced regular 0600");
    check(readFile(path).contains("token=SECRET1"),
          "batch1200 replaced store holds survivor");
    check(readFile(target) == QByteArray("VICTIM-BYTES"),
          "batch1200 victim untouched");

    // Planted FIFO: save must replace it, never block on open.
    QFile::remove(path);
    check(writeFile(path, kSeed, 0600), "batch1200 reseed for FIFO");
    {
        PodcastsBackend b;
        check(b.subscriptions().size() == 2, "batch1200 FIFO-phase loads");
        QFile::remove(path);
        check(::mkfifo(path.toUtf8().constData(), 0600) == 0,
              "batch1200 plant FIFO store");
        b.unsubscribe(QStringLiteral("https://example.com/b.xml")); // red: blocks
        check(b.error().isEmpty(), "batch1200 FIFO save no error");
    }
    check(QFileInfo(path).isFile() && modeOf(path) == 0600,
          "batch1200 FIFO replaced regular 0600");
    check(readFile(path).contains("token=SECRET1"),
          "batch1200 FIFO-phase survivor exact");

    std::printf("storeprivate-batch1200: %d/%d %s\n",
                total - failures, total,
                failures ? "FAIL" : "ALL PASS");
    return failures ? 1 : 0;
}
