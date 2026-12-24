// Security batch451 harness: deleted-photos.json /
// photo-locations.json store intake. Both files are loaded in the
// PhotosBackend constructor; a planted FIFO/device symlink must
// not hang Photos on open, an oversize store must not stream
// whole, and drifted entries (unbounded count/path/label,
// bidi/control label spoofing, string coordinates invented as a
// fix) must not be loaded or persisted verbatim. Legit stores
// keep working. Config isolated via XDG_CONFIG_HOME (runner).
#include "backend.h"
#include "autolibrary.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>
static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(data) == data.size();
}
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-photos-test"));
    using namespace GlassAutoLibrary;
    const QString hex64(64, QLatin1Char('a'));

    // --- parse caps / drift ---
    QByteArray many = "[";
    for (int i = 0; i < 20000; ++i) {
        if (i) many += ',';
        many += "{\"path\":\"/p/" + QByteArray::number(i)
            + ".jpg\",\"hash\":\"" + hex64.toLatin1() + "\"}";
    }
    many += ']';
    check(parseTombstones(many).size() <= 10000,
          "tombstone count capped");
    const QString longPath = QStringLiteral("/p/")
        + QString(5000, QLatin1Char('x')) + QStringLiteral(".jpg");
    check(parseTombstones(
              "[{\"path\":\"" + longPath.toUtf8() + "\"}]").isEmpty(),
          "oversize tombstone path dropped");
    check(parseTombstones("[{\"hash\":\"not-a-hash\"}]").isEmpty(),
          "non-hex hash-only tombstone dropped");
    check(parseTombstones("[{\"path\":\"/p/a.jpg\",\"hash\":\""
                          + hex64.toLatin1() + "\"}]").size() == 1,
          "legit tombstone kept");

    QByteArray manyLoc = "{";
    for (int i = 0; i < 20000; ++i) {
        if (i) manyLoc += ',';
        manyLoc += "\"/p/" + QByteArray::number(i)
            + ".jpg\":{\"lat\":19.0,\"lon\":72.0,\"label\":\"x\"}";
    }
    manyLoc += '}';
    check(parseUserLocations(manyLoc).size() <= 10000,
          "user location count capped");
    const QString spoof = QStringLiteral("Home")
        + QChar(0x202E) + QStringLiteral("evil")
        + QChar(0x0007) + QString(400, QLatin1Char('y'));
    auto locs = parseUserLocations(
        "{\" /p/a.jpg\":{\"lat\":19,\"lon\":72}}"); // junk key shape
    Q_UNUSED(locs);
    QByteArray spoofJson = "{\"/p/a.jpg\":{\"lat\":19.0,\"lon\":72.0,"
        "\"label\":\"";
    spoofJson += spoof.toUtf8().replace("\x07", "\\u0007")
                     .replace(QString(QChar(0x202E)).toUtf8(),
                              "\\u202e");
    spoofJson += "\"}}";
    auto parsed = parseUserLocations(spoofJson);
    const QString label = parsed.value(QStringLiteral("/p/a.jpg")).label;
    check(parsed.size() == 1 && !label.contains(QChar(0x202E))
              && !label.contains(QChar(0x0007))
              && label.size() <= 256,
          "location label spoof-stripped and capped");
    check(parseUserLocations(
              "{\"/p/a.jpg\":{\"lat\":\"19\",\"lon\":72.0}}").isEmpty(),
          "string latitude not invented as a fix");
    check(parseUserLocations(
              "{\"/p/a.jpg\":{\"lat\":19.076,\"lon\":72.8777,"
              "\"label\":\"Mumbai\"}}")
                  .value(QStringLiteral("/p/a.jpg")).label
              == QStringLiteral("Mumbai"),
          "legit location kept");

    // --- constructor store load: FIFO must not hang ---
    const QString cfg = QStandardPaths::writableLocation(
        QStandardPaths::AppConfigLocation);
    QDir().mkpath(cfg);
    const QString tomb = cfg + QStringLiteral("/deleted-photos.json");
    const QString locf = cfg + QStringLiteral("/photo-locations.json");
    QFile::remove(tomb); QFile::remove(locf);
    check(::mkfifo(tomb.toLocal8Bit().constData(), 0600) == 0,
          "fifo tombstone planted");
    check(::mkfifo(locf.toLocal8Bit().constData(), 0600) == 0,
          "fifo locations planted");
    {
        PhotosBackend backend; // red: blocks opening the FIFO
        check(true, "backend constructs with FIFO stores");
    }
    QFile::remove(tomb); QFile::remove(locf);

    // --- oversize store refused, legit store loads ---
    QByteArray big = "{\"/p/a.jpg\":{\"lat\":19.0,\"lon\":72.0,"
                     "\"label\":\"";
    big += QByteArray(9 * 1024 * 1024, 'z');
    big += "\"}}";
    check(writeFile(locf, big), "oversize locations written");
    {
        PhotosBackend backend;
        check(backend.photoLocation(QStringLiteral("/p/a.jpg")).isEmpty(),
              "oversize locations store not loaded");
    }
    check(writeFile(locf,
                    "{\"/p/a.jpg\":{\"lat\":19.076,\"lon\":72.8777,"
                    "\"label\":\"Mumbai\"}}"),
          "legit locations written");
    check(writeFile(tomb, "[{\"path\":\"/p/gone.jpg\",\"hash\":\""
                              + hex64.toLatin1() + "\"}]"),
          "legit tombstones written");
    {
        PhotosBackend backend;
        check(backend.photoLocation(QStringLiteral("/p/a.jpg"))
                      .value(QStringLiteral("label")).toString()
                  == QStringLiteral("Mumbai"),
              "legit location loads in backend");
        check(backend.setPhotoLocation(
                  QStringLiteral("/p/b.jpg"), 19.0, 72.0, spoof),
              "setPhotoLocation accepts");
        const QString saved = backend
            .photoLocation(QStringLiteral("/p/b.jpg"))
            .value(QStringLiteral("label")).toString();
        check(!saved.contains(QChar(0x202E))
                  && !saved.contains(QChar(0x0007))
                  && saved.size() <= 256,
              "setPhotoLocation label cleaned before persist");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
