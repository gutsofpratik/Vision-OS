// Security batch731: notification app_icon is sender-controlled
// (any session-bus client can call Notify; browsers republish
// web notifications the same way). NotificationCard.qml feeds
// Apps.resolveIconName(item.icon) into an Image source, and
// resolveWithIndex returned ANY existing absolute path verbatim
// -- a FIFO/device (loader thread blocks), an oversize decode
// bomb, or a non-image file -- while a name containing '/' could
// walk out of /usr/share/pixmaps via the fallback candidate.
// Real AppsModel, icons resolved exactly as the card resolves.
#include <QGuiApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include "appsmodel.h"

static int failures = 0, checks = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) ++failures;
}
static void writeFile(const QString& path, qint64 size = 4) {
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write("icon");
    if (size > 4) f.resize(size);
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString png = tmp.path() + QStringLiteral("/app.png");
    writeFile(png);
    const QString svg = tmp.path() + QStringLiteral("/app.svg");
    writeFile(svg);
    const QString jpg = tmp.path() + QStringLiteral("/app.jpg");
    writeFile(jpg);
    const QString fifo = tmp.path() + QStringLiteral("/pipe.png");
    mkfifo(fifo.toUtf8().constData(), 0600);
    const QString big = tmp.path() + QStringLiteral("/big.png");
    writeFile(big, 64 * 1024 * 1024);
    const QString noext = tmp.path() + QStringLiteral("/passwd");
    writeFile(noext);
    const QString dirPng = tmp.path() + QStringLiteral("/dir.png");
    QDir().mkpath(dirPng);
    const QString linkPng = tmp.path() + QStringLiteral("/link.png");
    QFile::link(png, linkPng);
    const QString linkFifo = tmp.path() + QStringLiteral("/linkfifo.png");
    QFile::link(fifo, linkFifo);

    AppsModel model;
    // Legit sender icons survive: absolute image files, symlink
    // to one (the user's own icon file is followed once).
    check("absolute png resolves", model.resolveIconName(png) == png);
    check("absolute svg resolves", model.resolveIconName(svg) == svg);
    check("absolute jpg resolves", model.resolveIconName(jpg) == jpg);
    check("symlink to png resolves",
          model.resolveIconName(linkPng) == linkPng);
    // Hostile absolute paths fall back to the bell tile (empty).
    check("fifo png refused", model.resolveIconName(fifo).isEmpty());
    check("symlink to fifo refused",
          model.resolveIconName(linkFifo).isEmpty());
    check("oversize png refused", model.resolveIconName(big).isEmpty());
    check("non-image file refused",
          model.resolveIconName(noext).isEmpty());
    check("directory png refused",
          model.resolveIconName(dirPng).isEmpty());
    check("/dev/null refused",
          model.resolveIconName(QStringLiteral("/dev/null")).isEmpty());
    // A name is a name: no path separators, no pixmaps walk-out.
    check("name with slash refused",
          model.resolveIconName(QStringLiteral("../../etc/passwd"))
              .isEmpty());
    check("empty icon empty", model.resolveIconName(QString()).isEmpty());
    check("unknown name empty",
          model.resolveIconName(QStringLiteral("no-such-icon-731"))
              .isEmpty());

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
