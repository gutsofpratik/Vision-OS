// Backend harness (security batch43): spectacle is never
// PATH-resolved. A temp-dir shadow first on PATH must never run
// (it could fake a capture, or really capture the screen itself
// and keep it); absent from trusted dirs = honest unavailable.
// The temp fake runs only under GLASS_SCREENSHOT_TEST_HARNESS=1,
// and even then with a fixed trusted PATH and loader hooks
// stripped. Run via tests/run-trusted-spectacle-test.sh.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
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
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
// Security batch68 (testing67 race): the fake redirection
// creates the record before printf flushes, so existence alone
// read an empty receipt under load. Wait for the complete
// record: trailing BASH_ENV line present and newline-ended.
static bool waitForRecord(const QString& path) {
    auto complete = [&] {
        const QString c = readFile(path);
        return c.contains("BASH_ENV=") && c.endsWith("\n");
    };
    for (int i = 0; i < 300 && !complete(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return complete();
}
static bool waitIdle(ShotBackend& shot) {
    for (int i = 0; i < 500 && shot.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !shot.busy();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-screenshot-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    qputenv("HOME", (root + "/home").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (root + "/config").toLocal8Bit());
    QDir().mkpath(root + "/home");

    const QString fakeBin = root + "/fakebin";
    QDir().mkpath(fakeBin);
    const QString marker = root + "/shadow-ran";
    qputenv("GLASS_SHADOW_MARKER", marker.toLocal8Bit());
    const QString fake = fakeBin + "/spectacle";
    writeFile(fake,
              "#!/bin/sh\n"
              "echo ran >> \"$GLASS_SHADOW_MARKER\"\n"
              "env > \"$GLASS_SHADOW_MARKER.env\"\n"
              "out=\n"
              "while [ $# -gt 0 ]; do\n"
              "  if [ \"$1\" = \"-o\" ]; then shift; out=$1; fi\n"
              "  shift\n"
              "done\n"
              "[ -n \"$out\" ] && printf 'fakepng' > \"$out\"\n"
              "exit 0\n");
    ::chmod(QFile::encodeName(fake).constData(), 0755);
    // Shadow first on PATH; loader hook planted for the child.
    qputenv("PATH", (fakeBin + ":/usr/bin:/bin").toLocal8Bit());
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qunsetenv("GLASS_SCREENSHOT_TEST_HARNESS");

    {
        ShotBackend shot;
        // Only a PATH shadow exists here (no trusted spectacle
        // in the harness image); if a trusted one ever appears
        // the shadow checks below still must hold.
        const bool trustedPresent =
            QFileInfo("/usr/bin/spectacle").isExecutable()
            || QFileInfo("/usr/local/bin/spectacle").isExecutable();
        if (!trustedPresent)
            check(!shot.available(),
                  "shadow-only spectacle is not available");
        shot.capture(QStringLiteral("full"), 0, false);
        check(waitIdle(shot), "capture settles");
        check(!QFileInfo::exists(marker),
              "PATH shadow spectacle never runs");
        if (!trustedPresent)
            check(shot.isError()
                      && shot.status().contains(
                             QStringLiteral("unavailable")),
                  "absent trusted spectacle refuses honestly");
    }

    // Explicit harness opt-in: the temp fake may run, but with
    // a fixed trusted PATH and no loader hooks.
    qputenv("GLASS_SCREENSHOT_TEST_HARNESS", "1");
    {
        ShotBackend shot;
        check(shot.available(), "harness fake counts as available");
        shot.capture(QStringLiteral("full"), 0, false);
        check(waitIdle(shot), "harness capture settles");
        check(QFileInfo::exists(marker), "harness fake ran");
        check(!shot.lastFile().isEmpty()
                  && QFileInfo::exists(shot.lastFile()),
              "harness capture saved its file");
        const QString env = readFile(marker + ".env");
        check(env.contains(QStringLiteral(
                  "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
                  "/usr/bin:/sbin:/bin\n")),
              "child PATH is the fixed trusted PATH");
        check(!env.contains(QStringLiteral("LD_PRELOAD")),
              "LD_PRELOAD stripped from child env");
        check(!env.contains(fakeBin),
              "shadow dir nowhere in child env PATH");
        // Handler opens (security batch66): revealInFolder/
        // openSaveFolder used QDesktopServices::openUrl with the
        // full env. Trusted xdg-open + scrubbed env instead.
        const QString record = fakeBin + "/xdg-record.txt";
        writeFile(fakeBin + "/xdg-open",
                  "#!/bin/sh\n"
                  "{ printf 'args:%s\\n' \"$*\"; "
                  "printf 'PATH=%s\\n' \"$PATH\"; "
                  "printf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-}\"; "
                  "printf 'BASH_ENV=%s\\n' \"${BASH_ENV-}\"; "
                  "} > \"" + record + "\"\n");
        ::chmod(QFile::encodeName(fakeBin + "/xdg-open").constData(), 0755);
        qputenv("BASH_ENV", "/tmp/evil.sh");
        check(shot.revealInFolder(shot.lastFile()),
              "screenshot handler revealInFolder ok");
        waitForRecord(record);
        const QString rec = readFile(record);
        check(rec.contains("file://"),
              "screenshot handler xdg-open received folder");
        check(rec.contains(QStringLiteral(
                  "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
                  "/usr/bin:/sbin:/bin\n")),
              "screenshot handler PATH is the fixed trusted PATH");
        check(rec.contains("LD_PRELOAD=\n")
                  && rec.contains("BASH_ENV=\n"),
              "screenshot handler LD_PRELOAD/BASH_ENV stripped");
        QFile::remove(record);
        shot.openSaveFolder();
        waitForRecord(record);
        check(readFile(record).contains("file://")
                  && !shot.isError(),
              "screenshot handler openSaveFolder via xdg-open");
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
