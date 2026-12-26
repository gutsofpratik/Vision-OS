// AppStream catalog read bounds (security batch346): the caps in
// appstream.cpp promise a hostile/corrupt catalog must not hang
// or OOM the Store, but readMaybeGzip opened whatever the scan
// handed it and readAll()ed it after a size check a FIFO or
// device reports as 0. A FIFO catalog blocks load() in open()
// forever; a catalog symlinked to /dev/zero streams unbounded
// into memory. Both must be refused as parse errors while a
// normal metainfo file still loads.
// Run via tests/run-appstream-limit-test.sh.
#include "../src/appstream.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString home = tmp.path() + QStringLiteral("/home");
    const QString data = tmp.path() + QStringLiteral("/data");
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_DATA_HOME", data.toUtf8());
    qputenv("XDG_DATA_DIRS", (tmp.path() + QStringLiteral("/xdg")).toUtf8());
    qunsetenv("GLASS_STORE_APPSTREAM_DIRS");

    // One normal metainfo component that must keep loading.
    check(writeFile(data + QStringLiteral("/metainfo/good.metainfo.xml"),
        "<component type=\"desktop-application\">"
        "<id>org.example.Good</id><name>Good App</name>"
        "<summary>A real component</summary></component>"),
        "fixture: normal metainfo written");

    // FIFO where a Flatpak remote catalog is expected: opening
    // it for read blocks until a writer appears (never).
    const QString fifoDir = home + QStringLiteral(
        "/.local/share/flatpak/appstream/fiforemote/x86_64/active");
    QDir().mkpath(fifoDir);
    check(::mkfifo((fifoDir + QStringLiteral("/appstream.xml"))
                       .toUtf8().constData(), 0600) == 0,
          "fixture: FIFO catalog planted");

    // Catalog symlinked to /dev/zero: size reports 0, so the
    // pre-read size check passes and readAll() never ends.
    const QString zeroDir = home + QStringLiteral(
        "/.local/share/flatpak/appstream/zeroremote/x86_64/active");
    QDir().mkpath(zeroDir);
    check(QFile::link(QStringLiteral("/dev/zero"),
                      zeroDir + QStringLiteral("/appstream.xml")),
          "fixture: /dev/zero catalog symlink planted");

    AppStreamIndex index;
    index.load(); // must return promptly, not hang/OOM
    check(index.loaded(), "load returns despite FIFO/device catalogs");
    check(index.componentCount() == 1,
          "only the normal component is indexed");
    const QVariantList rows = index.catalogRows(10);
    check(rows.size() == 1
              && rows.first().toMap()
                     .value(QStringLiteral("appstreamId")).toString()
                     == QStringLiteral("org.example.Good"),
          "normal component still listed");
    check(index.status().contains(QStringLiteral("parse error")),
          "refused catalogs counted honestly in status");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
