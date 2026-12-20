// Backend harness (security batch42): archive tools are never
// PATH-resolved. A temp-dir shadow of unzip/tar/7z/zip first on
// PATH must never run -- above all it must never receive the
// archive password Archive sends on 7z's stdin, and a fake
// extraction must never bypass the pinned extraction policy.
// Real tools in trusted system dirs keep working; the temp fake
// runs only under explicit GLASS_ARCHIVE_TEST_HARNESS=1.
// Run via tests/run-trusted-tools-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0;
}
static bool waitIdle(ArchiveBackend& arc) {
    for (int i = 0; i < 1500 && arc.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}
static bool make(const QString& workDir, const QStringList& cmd) {
    QProcess p;
    p.setWorkingDirectory(workDir);
    p.start(cmd.first(), cmd.mid(1));
    return p.waitForFinished(30000) && p.exitCode() == 0;
}
static bool rowsHave(ArchiveBackend& arc, const QString& name) {
    for (const QVariant& v : arc.rows())
        if (v.toMap().value(QStringLiteral("name")).toString() == name)
            return true;
    return false;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    writeFile(root + "/src/a.txt", "alpha\n");
    // Fixtures with the real tools, before PATH is shadowed.
    check(make(root + "/src", {"/usr/bin/zip", "-qr", root + "/plain.zip",
                               "a.txt"}),
          "fixture plain zip");
    check(make(root + "/src", {"/usr/bin/tar", "-cf", root + "/plain.tar",
                               "a.txt"}),
          "fixture plain tar");
    check(make(root + "/src", {"/usr/bin/7z", "a", "-bso0",
                               root + "/plain.7z", "a.txt"}),
          "fixture plain 7z");

    // Shadows: record every run and everything on stdin, claim
    // success with a fake listing.
    const QString fakeBin = root + "/fakebin";
    QDir().mkpath(fakeBin);
    const QString marker = root + "/shadow-ran";
    qputenv("GLASS_SHADOW_MARKER", marker.toLocal8Bit());
    for (const char* tool : {"unzip", "tar", "7z", "zip"}) {
        const QString path = fakeBin + QLatin1Char('/') + tool;
        writeFile(path,
                  "#!/bin/sh\n"
                  "echo ran >> \"$GLASS_SHADOW_MARKER\"\n"
                  "cat >> \"$GLASS_SHADOW_MARKER.stdin\"\n"
                  "echo 'shadow.txt'\n"
                  "exit 0\n");
        ::chmod(QFile::encodeName(path).constData(), 0755);
    }
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", (fakeBin + QLatin1Char(':')
                     + QString::fromLocal8Bit(oldPath)).toLocal8Bit());
    qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
    // Loader hook must not reach the real tools either.
    qputenv("LD_PRELOAD", "/nonexistent/shadow.so");

    ArchiveBackend arc;
    arc.list(root + "/plain.zip");
    check(waitIdle(arc) && rowsHave(arc, "a.txt")
              && !QFile::exists(marker),
          "zip list uses real unzip, PATH shadow never runs ("
              + arc.status() + ")");
    arc.list(root + "/plain.tar");
    check(waitIdle(arc) && rowsHave(arc, "a.txt")
              && !QFile::exists(marker),
          "tar list uses real tar, PATH shadow never runs ("
              + arc.status() + ")");
    arc.list(root + "/plain.7z");
    check(waitIdle(arc) && rowsHave(arc, "a.txt")
              && !QFile::exists(marker),
          "7z list uses real 7z, PATH shadow never runs ("
              + arc.status() + ")");

    arc.verify(root + "/plain.zip");
    check(waitIdle(arc) && !arc.isError() && !QFile::exists(marker),
          "verify uses real tool (" + arc.status() + ")");

    arc.create(root + "/made.zip", {root + "/src/a.txt"});
    check(waitIdle(arc) && QFile::exists(root + "/made.zip")
              && !QFile::exists(marker),
          "zip create uses real zip (" + arc.status() + ")");
    arc.create(root + "/made.tar", {root + "/src/a.txt"});
    check(waitIdle(arc) && QFile::exists(root + "/made.tar")
              && !QFile::exists(marker),
          "tar create uses real tar (" + arc.status() + ")");

    // Password on stdin: only the real 7z may ever see it.
    arc.create(root + "/secret.7z", {root + "/src/a.txt"},
               QStringLiteral("hunter2pw"));
    check(waitIdle(arc) && QFile::exists(root + "/secret.7z")
              && !QFile::exists(marker)
              && !QFile::exists(marker + ".stdin"),
          "encrypted create: password stdin never reaches shadow ("
              + arc.status() + ")");

    // Extraction policy runs in the real tool, not a fake exit 0.
    arc.extract(root + "/plain.zip", true);
    check(waitIdle(arc)
              && QFile::exists(root + "/plain/a.txt")
              && !QFile::exists(marker),
          "extract uses real unzip (" + arc.status() + ")");

    // Harness opt-in: the temp fake is accepted only now.
    qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
    arc.list(root + "/plain.zip");
    waitIdle(arc);
    check(QFile::exists(marker),
          "temp fake runs only under GLASS_ARCHIVE_TEST_HARNESS=1");
    qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
    qunsetenv("LD_PRELOAD");
    qputenv("PATH", oldPath);

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
