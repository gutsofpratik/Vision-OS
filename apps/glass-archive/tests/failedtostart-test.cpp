// Backend harness (backend batch51): a job whose tool cannot even
// start (QProcess::FailedToStart, no finished signal) must leave
// the same honest state as a tool that ran and failed. A failed
// List must not keep the previous archive's rows/name on screen
// (Extract stayed enabled against a stale listing); a failed
// encrypted Create must not keep the session password or a
// partial file. Extract/Verify failures keep the listing, since
// the archive on screen is still the listed one.
// The unstartable tool is a harness fake with a nonexistent
// interpreter: executable at resolve time, exec fails.
// Run via tests/run-failedtostart-test.sh.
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

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    writeFile(root + "/src/a.txt", "alpha\n");
    check(make(root + "/src", {"/usr/bin/zip", "-qr", root + "/plain.zip",
                               "a.txt"}),
          "fixture plain zip");
    check(make(root + "/src", {"/usr/bin/zip", "-qr", root + "/other.zip",
                               "a.txt"}),
          "fixture other zip");
    writeFile(root + "/corrupt.zip", "not a zip at all\n");

    // Unstartable fakes for every tool Archive resolves.
    const QString fakeBin = root + "/fakebin";
    QDir().mkpath(fakeBin);
    for (const char* tool : {"unzip", "tar", "7z", "zip"}) {
        const QString path = fakeBin + QLatin1Char('/') + tool;
        writeFile(path, "#!/nonexistent/glass-archive-interp\nexit 0\n");
        ::chmod(QFile::encodeName(path).constData(), 0755);
    }
    const QByteArray oldPath = qgetenv("PATH");
    auto toolsBroken = [&] {
        qputenv("PATH", (fakeBin + QLatin1Char(':')
                         + QString::fromLocal8Bit(oldPath)).toLocal8Bit());
        qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
    };
    auto toolsReal = [&] {
        qputenv("PATH", oldPath);
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
    };

    ArchiveBackend arc;
    toolsReal();
    arc.list(root + "/plain.zip");
    bool idle = waitIdle(arc);
    check(idle && arc.rows().size() == 1
              && arc.archiveName() == QStringLiteral("plain.zip"),
          "baseline list shows plain.zip: " + arc.status());

    // List whose tool cannot start: no stale rows/name may survive.
    toolsBroken();
    arc.list(root + "/other.zip");
    idle = waitIdle(arc);
    check(idle && arc.isError()
              && arc.status().contains(QStringLiteral("Could not start")),
          "list FailedToStart reported: " + arc.status());
    check(arc.rows().isEmpty() && arc.entries().isEmpty()
              && arc.unsafeCount() == 0,
          "list FailedToStart clears stale rows/entries");
    check(arc.archiveName().isEmpty() && arc.archiveInfo().isEmpty(),
          "list FailedToStart clears stale archive name/info (name="
              + arc.archiveName() + ")");

    // Recovery: the real tool lists again afterwards.
    toolsReal();
    arc.list(root + "/plain.zip");
    idle = waitIdle(arc);
    check(idle && arc.rows().size() == 1
              && arc.archiveName() == QStringLiteral("plain.zip"),
          "list recovers after FailedToStart: " + arc.status());

    // A tool that runs and fails (corrupt archive) clears the same.
    arc.list(root + "/corrupt.zip");
    idle = waitIdle(arc);
    check(idle && arc.isError() && arc.rows().isEmpty()
              && arc.archiveName().isEmpty()
              && arc.archiveInfo().isEmpty(),
          "list finished-failure clears rows/name: " + arc.status());

    // Verify whose tool cannot start keeps the current listing.
    arc.list(root + "/plain.zip");
    idle = waitIdle(arc);
    check(idle && arc.rows().size() == 1, "re-list plain.zip");
    toolsBroken();
    arc.verify(root + "/plain.zip");
    idle = waitIdle(arc);
    check(idle && arc.isError() && arc.rows().size() == 1
              && arc.archiveName() == QStringLiteral("plain.zip"),
          "verify FailedToStart keeps listing: " + arc.status());

    // Extract whose tool cannot start keeps the listing too, and
    // writes nothing.
    arc.extract(root + "/plain.zip", true);
    idle = waitIdle(arc);
    check(idle && arc.isError() && arc.rows().size() == 1
              && !QFile::exists(root + "/plain/a.txt"),
          "extract FailedToStart keeps listing, writes nothing: "
              + arc.status());
    toolsReal();

    // Encrypted Create whose tool cannot start: no partial file,
    // and the session password is forgotten -- a real encrypted
    // archive later placed at that path with a different password
    // must ask cleanly, not retry the forgotten one as "wrong".
    toolsBroken();
    arc.create(root + "/enc.7z", {root + "/src/a.txt"},
               QStringLiteral("first-password"));
    idle = waitIdle(arc);
    check(idle && arc.isError() && !QFile::exists(root + "/enc.7z"),
          "create FailedToStart leaves no partial: " + arc.status());
    toolsReal();
    check(make(root + "/src",
               {"/usr/bin/7z", "a", "-bso0", "-mhe=on",
                "-psecond-password", root + "/enc.7z", "a.txt"}),
          "fixture real encrypted 7z at same path");
    arc.list(root + "/enc.7z");
    idle = waitIdle(arc);
    check(idle && arc.passwordPending() && arc.passwordError().isEmpty(),
          "failed create forgot its password (pending="
              + QString::number(arc.passwordPending()) + " error='"
              + arc.passwordError() + "' status: " + arc.status() + ")");
    arc.cancelPassword();

    std::printf(failures ? "%d failure(s)\n" : "all pass\n", failures);
    return failures ? 1 : 0;
}
