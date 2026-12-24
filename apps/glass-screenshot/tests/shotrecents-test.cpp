// Backend batch478: Screenshot recent captures (refreshRecents)
// must stay bounded and honest on hostile save-folder contents:
// refreshRecents() runs on the GUI thread in the constructor and
// after every capture/save/trash/location change, and it loaded
// EVERY matching file with entryInfoList before capping the strip
// at 18, so a flooded Pictures/Desktop/Downloads/custom folder
// froze Screenshot on open. A symlink to a FIFO matching
// *-annotated*.png was listed as a recent capture (its thumbnail
// Image and open/copy paths then open the FIFO), and bidi/control
// characters in a filename spoofed the strip/accessible name.
// Normal captures (incl. symlink-to-regular) unchanged, newest
// first, path byte-exact so open/trash target the real file.
#include "backend.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QVariantMap>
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
    return f.open(QIODevice::WriteOnly) && f.write("png") == 3;
}
static QStringList names(const ShotBackend& b) {
    QStringList out;
    for (const QVariant& v : b.recents())
        out << v.toMap().value(QStringLiteral("name")).toString();
    return out;
}
static QStringList paths(const ShotBackend& b) {
    QStringList out;
    for (const QVariant& v : b.recents())
        out << v.toMap().value(QStringLiteral("path")).toString();
    return out;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir home;
    check(home.isValid(), "temp home");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    const QString pics = home.path() + QStringLiteral("/Pictures");
    check(QDir().mkpath(pics), "pictures dir");

    const QString older = pics + "/Glass Screenshot 2026-12-24 10.00.00.png";
    const QString newer = pics + "/Glass Screenshot 2026-12-24 11.00.00.png";
    check(writeFile(older) && writeFile(newer), "normal captures written");
    { QFile f(older); f.open(QIODevice::ReadWrite);
      f.setFileTime(QDateTime::fromSecsSinceEpoch(1700000000),
                    QFileDevice::FileModificationTime); }
    { QFile f(newer); f.open(QIODevice::ReadWrite);
      f.setFileTime(QDateTime::fromSecsSinceEpoch(1700003600),
                    QFileDevice::FileModificationTime); }
    // Symlink to a regular capture still lists (path = the link).
    const QString linkReg = pics + "/linked-annotated.png";
    check(::symlink(newer.toUtf8().constData(),
                    linkReg.toUtf8().constData()) == 0,
          "symlink-to-regular planted");
    // Symlink to a FIFO and a dangling link are not captures.
    const QString fifo = home.path() + "/victim-fifo";
    check(::mkfifo(fifo.toUtf8().constData(), 0600) == 0, "fifo planted");
    const QString linkFifo = pics + "/evil-annotated.png";
    check(::symlink(fifo.toUtf8().constData(),
                    linkFifo.toUtf8().constData()) == 0,
          "symlink-to-fifo planted");
    const QString linkDangling = pics + "/gone-cropped.png";
    check(::symlink((home.path() + "/nope").toUtf8().constData(),
                    linkDangling.toUtf8().constData()) == 0,
          "dangling symlink planted");
    // Bidi override + control char spoof the displayed name.
    const QString spoofName =
        QStringLiteral("Safe\u202Eevil\u0007-annotated.png");
    const QString spoof = pics + QLatin1Char('/') + spoofName;
    check(writeFile(spoof), "spoof-name capture written");

    {
        ShotBackend b;
        const QStringList ns = names(b);
        const QStringList ps = paths(b);
        check(ns.contains(QStringLiteral(
                  "Glass Screenshot 2026-12-24 11.00.00.png")),
              "newer capture listed");
        check(ns.contains(QStringLiteral("linked-annotated.png")),
              "symlink-to-regular listed");
        check(!ps.contains(linkFifo),
              "symlink-to-FIFO not listed as a capture");
        check(!ps.contains(linkDangling),
              "dangling symlink not listed as a capture");
        check(ps.contains(spoof), "spoof path byte-exact");
        bool clean = true;
        for (const QString& n : ns)
            if (n.contains(QChar(0x202E)) || n.contains(QChar(0x0007)))
                clean = false;
        check(clean, "bidi/control stripped from displayed names");
        check(ns.contains(QStringLiteral("Safeevil-annotated.png")),
              "spoof name shown cleaned");
        const int iNew = ps.indexOf(newer), iOld = ps.indexOf(older);
        check(iNew >= 0 && iOld >= 0 && iNew < iOld,
              "newest first preserved");
        check(!b.status().contains(QStringLiteral("may be missing")),
              "no truncation note when folder fits");
    }

    // Flood: far more matching files than the strip can show.
    // The scan must cap candidates and say some may be missing
    // instead of loading/sorting every entry on the GUI thread.
    for (int i = 0; i < 10005; ++i) {
        QFile f(pics + QStringLiteral("/flood%1-annotated.png").arg(i));
        if (!f.open(QIODevice::WriteOnly)) break;
        f.write("x");
    }
    {
        ShotBackend b;
        check(b.recents().size() <= 18, "recents strip capped at 18");
        check(b.status().contains(QStringLiteral("may be missing")),
              "flood truncation honestly reported");
    }
    std::printf(failures ? "FAILURES %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
