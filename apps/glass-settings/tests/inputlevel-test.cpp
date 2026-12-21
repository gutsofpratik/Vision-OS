// Backend harness: sampleInputLevel's parecord is a trusted
// tool (it captures the microphone) launched directly, not via
// run(). It must still get the trusted-tool environment
// (fixed PATH, LD_*/shell hooks stripped) and a FailedToStart
// must be reported honestly at once: before the fix the child
// inherited the full session env, and a parecord that could
// not start (vanished/unexecutable between resolve and start)
// was reported 700 ms later as "No microphone signal" -- a
// claim about the microphone that was never sampled.
// Run via tests/run-inputlevel-test.sh.
#include "settingsbackend.h"
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
template <typename Pred> static bool waitFor(Pred pred, int ms) {
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < ms) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return pred();
}
static bool writeFake(const QString& path, const QByteArray& body) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(body);
    f.close();
    return QFile::setPermissions(
        path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                  | QFileDevice::ExeOwner);
}

int main(int argc, char* argv[]) {
    // trustedExe's harness exception only accepts canonical
    // temp paths, so pin the fake under /tmp explicitly.
    QTemporaryDir fakeDir(
        QStringLiteral("/tmp/glass-settings-inputlevel-XXXXXX"));
    if (!fakeDir.isValid()) {
        std::printf("FAIL temp dir\n");
        return 1;
    }
    const QString fake = fakeDir.path() + QStringLiteral("/parecord");
    const QString marker = fakeDir.path() + QStringLiteral("/env");
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    qputenv("PATH", (fakeDir.path() + QLatin1Char(':')
                     + qEnvironmentVariable("PATH"))
                        .toUtf8());
    qputenv("LD_PRELOAD", "/tmp/glass-evil-preload.so");
    qputenv("BASH_ENV", "/tmp/glass-evil-bash-env.sh");
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(
        QStringLiteral("glass-test"));
    QGuiApplication::setApplicationName(
        QStringLiteral("glass-settings-inputlevel-test"));
    SettingsBackend backend;
    QCoreApplication::processEvents();

    // Phase 1: parecord resolves but cannot start (bad
    // interpreter = exec fails, FailedToStart, no finished()).
    check(writeFake(fake, "#!/nonexistent/glass-interp\n"),
          "fixture bad-interpreter parecord");
    QElapsedTimer timer;
    timer.start();
    backend.sampleInputLevel();
    const bool reported = waitFor(
        [&] {
            return backend.inputLevel().contains(
                QStringLiteral("could not start"));
        },
        3000);
    check(reported,
          "FailedToStart reported honestly, not as silence: "
              + backend.inputLevel());
    check(!backend.inputLevel().contains(
              QStringLiteral("No microphone signal")),
          "no fake no-signal claim for an unsampled microphone");

    // Phase 2: a working parecord right after -- the sampling
    // flag must have been cleared by the FailedToStart exit,
    // the level must be the real peak, and the child env must
    // be scrubbed (no LD_PRELOAD / BASH_ENV, trusted PATH).
    const QByteArray script =
        "#!/usr/bin/env python3\n"
        "import os, sys\n"
        "open('" + marker.toUtf8() + "', 'w').write(\n"
        "    '\\n'.join(k + '=' + v for k, v in os.environ.items()))\n"
        "sys.stdout.buffer.write(b'\\x00\\x40' * 4000)\n"
        "sys.stdout.buffer.flush()\n";
    check(writeFake(fake, script), "fixture working parecord");
    backend.sampleInputLevel();
    const bool peak = waitFor(
        [&] {
            return backend.inputLevel().contains(
                QStringLiteral("dB peak"));
        },
        4000);
    check(peak, "sample after FailedToStart runs, real peak: "
                    + backend.inputLevel());
    QFile mf(marker);
    const QString env = mf.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(mf.readAll())
        : QString();
    check(!env.isEmpty() && !env.contains(QStringLiteral("LD_PRELOAD="))
              && !env.contains(QStringLiteral("BASH_ENV=")),
          "parecord env scrubbed of loader/shell hooks");
    check(env.contains(QStringLiteral(
              "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
              "/usr/bin:/sbin:/bin")),
          "parecord PATH starts with the trusted dirs");

    std::printf(failures ? "%d FAILURE(S)\n" : "ALL PASS\n",
                failures);
    return failures ? 1 : 0;
}
