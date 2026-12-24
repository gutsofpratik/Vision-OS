// Backend batch483: Camera recent-photos strip (refresh() ->
// m_photos/recentPhotos) must stay bounded and honest on
// hostile Pictures contents. refresh() runs on the GUI thread
// in the constructor, on hotplug and after capture/trash, and
// it entryInfoList-loaded + sorted EVERY matching file in
// ~/Pictures before capping the strip at 24, so a flooded
// Pictures froze Camera on open. QDir::Files lists a symlink
// whatever it points at, so a symlink-to-FIFO *.jpg was
// listed as a recent photo and QImageReader/thumbnail/open
// then opened the FIFO (hang). Bidi/control filename chars
// spoofed the strip/accessible/viewer name. Normal captures
// (incl. symlink-to-regular) unchanged, newest first, path
// byte-exact so open/trash target the real file.
#include "recentphotos.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const char* name) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write("jpg") == 3;
}
static void setMtime(const QString& path, qint64 secs) {
    QFile f(path);
    if (f.open(QIODevice::ReadWrite))
        f.setFileTime(QDateTime::fromSecsSinceEpoch(secs),
                      QFileDevice::FileModificationTime);
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir home;
    check(home.isValid(), "temp home");
    const QString pics = home.path() + QStringLiteral("/Pictures");
    check(QDir().mkpath(pics), "pictures dir");

    const QString older = pics + "/Glass Camera 2026-12-24 10.00.00.jpg";
    const QString newer = pics + "/Glass Camera 2026-12-24 11.00.00.mp4";
    check(writeFile(older) && writeFile(newer), "normal captures written");
    setMtime(older, 1700000000);
    setMtime(newer, 1700003600);
    const QString linkReg = pics + "/linked.jpg";
    check(::symlink(older.toUtf8().constData(),
                    linkReg.toUtf8().constData()) == 0,
          "symlink-to-regular planted");
    // (no mtime set on the link: QFile follows it to the target)
    const QString fifo = home.path() + "/victim-fifo";
    check(::mkfifo(fifo.toUtf8().constData(), 0600) == 0, "fifo planted");
    const QString linkFifo = pics + "/evil.jpg";
    check(::symlink(fifo.toUtf8().constData(),
                    linkFifo.toUtf8().constData()) == 0,
          "symlink-to-fifo planted");
    const QString directFifo = pics + "/direct.png";
    check(::mkfifo(directFifo.toUtf8().constData(), 0600) == 0,
          "direct fifo planted");
    const QString linkDangling = pics + "/gone.webp";
    check(::symlink((home.path() + "/nope").toUtf8().constData(),
                    linkDangling.toUtf8().constData()) == 0,
          "dangling symlink planted");
    const QString spoofName =
        QStringLiteral("Safe\u202Eevil\u0007.jpg");
    const QString spoof = pics + QLatin1Char('/') + spoofName;
    check(writeFile(spoof), "spoof-name capture written");
    setMtime(spoof, 1700010800);
    check(writeFile(pics + "/notes.txt"), "non-media ignored setup");

    {
        const auto scan = RecentPhotos::scan(pics);
        QStringList paths;
        for (const QFileInfo& fi : scan.files)
            paths << fi.absoluteFilePath();
        check(paths.contains(newer) && paths.contains(older),
              "normal photo+video listed");
        check(paths.contains(linkReg), "symlink-to-regular listed");
        check(!paths.contains(linkFifo),
              "symlink-to-FIFO not listed as a photo");
        check(!paths.contains(directFifo),
              "direct FIFO not listed as a photo");
        check(!paths.contains(linkDangling),
              "dangling symlink not listed");
        check(paths.contains(spoof), "spoof path byte-exact");
        check(!paths.contains(pics + "/notes.txt"),
              "non-media file not listed");
        check(paths.size() >= 3 && paths.first() == spoof
                  && paths.indexOf(newer) < paths.indexOf(older),
              "newest first preserved");
        check(!scan.truncated, "no truncation when folder fits");
        check(RecentPhotos::cleanName(QFileInfo(spoof))
                  == QStringLiteral("Safeevil.jpg"),
              "bidi/control stripped from displayed name");
        check(RecentPhotos::cleanName(QFileInfo(older))
                  == QStringLiteral("Glass Camera 2026-12-24 10.00.00.jpg"),
              "normal name unchanged");
    }

    // Flood: far more matching files than the strip can show.
    for (int i = 0; i < 10005; ++i) {
        QFile f(pics + QStringLiteral("/flood%1.jpg").arg(i));
        if (!f.open(QIODevice::WriteOnly)) break;
    }
    {
        const auto scan = RecentPhotos::scan(pics);
        check(scan.files.size() <= RecentPhotos::kStripSize,
              "flood strip capped");
        check(scan.truncated, "flood truncation reported, not silent");
        check(!RecentPhotos::kScanNote.isEmpty()
                  && RecentPhotos::kScanNote.contains(
                         QStringLiteral("may be missing")),
              "scan note honest");
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
