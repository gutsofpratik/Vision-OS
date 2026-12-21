// Backend harness (backend batch50): a hung spectacle must
// not wedge a bounded capture forever. Full-screen and
// active-window captures are bounded (the chosen delay, at
// most 60 s, plus the capture itself), so they carry a hang
// watchdog; region capture legitimately waits for the user
// to drag a selection and is never watchdog-killed. A
// timeout kills only the capture tool, removes any partial
// file, clears busy and reports honestly; cancel and normal
// completion stop the watchdog so it never fires late into
// a later capture. GLASS_SCREENSHOT_CAPTURE_TIMEOUT_MS caps
// the total wait (test harness / very slow machines), the
// Photos/Translate env pattern. Run via
// tests/run-capture-watchdog-test.sh.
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
static void pump(int ms) {
    for (int i = 0; i < ms / 10; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
}
static bool waitIdle(ShotBackend& shot, int timeoutMs = 4000) {
    for (int i = 0; i < timeoutMs / 10 && shot.busy(); ++i) {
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

    // Fake spectacle: mode file says "hang" (sleep, write
    // nothing) or "ok" (write the -o file, exit 0). Absolute
    // /bin/sleep: the child PATH is the fixed trusted PATH.
    const QString fakeBin = root + "/fakebin";
    QDir().mkpath(fakeBin);
    const QString modeFile = root + "/fake-mode";
    qputenv("GLASS_FAKE_MODE_FILE", modeFile.toLocal8Bit());
    const QString fake = fakeBin + "/spectacle";
    writeFile(fake,
              "#!/bin/sh\n"
              "mode=$(cat \"$GLASS_FAKE_MODE_FILE\" 2>/dev/null)\n"
              "if [ \"$mode\" = hang ]; then exec /bin/sleep 30; fi\n"
              "out=\n"
              "while [ $# -gt 0 ]; do\n"
              "  if [ \"$1\" = \"-o\" ]; then shift; out=$1; fi\n"
              "  shift\n"
              "done\n"
              "[ -n \"$out\" ] && printf 'fakepng' > \"$out\"\n"
              "exit 0\n");
    ::chmod(QFile::encodeName(fake).constData(), 0755);
    qputenv("PATH", (fakeBin + ":/usr/bin:/bin").toLocal8Bit());
    qputenv("GLASS_SCREENSHOT_TEST_HARNESS", "1");
    qputenv("GLASS_SCREENSHOT_CAPTURE_TIMEOUT_MS", "300");

    ShotBackend shot;
    check(shot.available(), "harness fake counts as available");

    // 1. Hung full-screen capture: watchdog fires, busy
    // clears, honest timed-out error, nothing saved.
    writeFile(modeFile, "hang");
    shot.capture(QStringLiteral("full"), 0, false);
    check(shot.busy(), "full capture starts busy");
    check(waitIdle(shot), "hung full capture settles (watchdog)");
    check(shot.isError()
              && shot.status().contains(QStringLiteral("timed out")),
          "timeout reported honestly");
    check(shot.lastFile().isEmpty(), "timeout saved nothing");

    // 2. A capture after the timeout still delivers, and the
    // stopped watchdog never fires late over its success.
    writeFile(modeFile, "ok");
    shot.capture(QStringLiteral("full"), 0, false);
    check(waitIdle(shot), "capture after timeout settles");
    check(!shot.lastFile().isEmpty()
              && QFileInfo::exists(shot.lastFile()),
          "capture after timeout saved its file");
    const QString savedStatus = shot.status();
    pump(600);
    check(shot.status() == savedStatus && !shot.isError(),
          "no late watchdog error after success");

    // 3. Region capture legitimately waits for the user's
    // selection: no watchdog, still busy past the cap, then
    // cancel settles it as cancelled with no late error.
    writeFile(modeFile, "hang");
    shot.capture(QStringLiteral("region"), 0, false);
    check(shot.busy(), "region capture starts busy");
    pump(700);
    check(shot.busy(), "region capture not watchdog-killed");
    shot.cancelCapture();
    check(waitIdle(shot), "region cancel settles");
    check(shot.status().contains(QStringLiteral("cancelled")),
          "region cancel reported as cancelled");
    pump(500);
    check(shot.status().contains(QStringLiteral("cancelled")),
          "no late watchdog error after region cancel");

    // 4. Cancel of a bounded capture stops the watchdog: no
    // timed-out error replaces the cancelled status.
    shot.capture(QStringLiteral("window"), 0, false);
    check(shot.busy(), "window capture starts busy");
    pump(100);
    shot.cancelCapture();
    check(waitIdle(shot), "window cancel settles");
    check(shot.status().contains(QStringLiteral("cancelled")),
          "window cancel reported as cancelled");
    pump(600);
    check(shot.status().contains(QStringLiteral("cancelled"))
              && !shot.status().contains(
                     QStringLiteral("timed out")),
          "cancel stops watchdog (no late timeout)");

    // 5. Hung window capture times out like full-screen.
    shot.capture(QStringLiteral("window"), 0, false);
    check(waitIdle(shot), "hung window capture settles (watchdog)");
    check(shot.isError()
              && shot.status().contains(QStringLiteral("timed out")),
          "window timeout reported honestly");

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
