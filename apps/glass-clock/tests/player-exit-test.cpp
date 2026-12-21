// Harness for Clock timer/preview player nonzero/crash exit
// honesty (backend.cpp). A player that starts but exits nonzero
// (paplay with no audio server, pw-play with a dead sink) or
// crashes must surface an honest error and, for the ringing
// timer, stop instead of respawning the failing player in a
// tight repeat loop until the 60 s cap (the alarm daemon
// already stops + logs on player exit; the app did not).
// Usage: player-exit-test <sounds-dir>
#include "backend.h"
#include <QCoreApplication>
#include <QEvent>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static int procChildren(ClockBackend& b) {
    return int(b.findChildren<QProcess*>(
                    QString(), Qt::FindDirectChildrenOnly).size());
}
template <typename Pred>
static bool waitFor(Pred pred, int ms = 3000) {
    for (int waited = 0; waited < ms && !pred(); waited += 10) {
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr,
                                           QEvent::DeferredDelete);
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    return pred();
}
static void pump(int ms) {
    for (int waited = 0; waited < ms; waited += 10) {
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr,
                                           QEvent::DeferredDelete);
        QThread::msleep(10);
    }
}
static QString g_countPath;
static int runCount() {
    QFile f(g_countPath);
    if (!f.open(QIODevice::ReadOnly)) return 0;
    return int(f.readAll().count('x'));
}
static bool writePlayer(const QString& dir, const QByteArray& tail) {
    QFile f(dir + QStringLiteral("/paplay"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write("#!/bin/sh\nprintf x >> '"
            + g_countPath.toLocal8Bit() + "'\n" + tail);
    f.close();
    return f.setPermissions(QFileDevice::ReadOwner
                            | QFileDevice::WriteOwner
                            | QFileDevice::ExeOwner);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        std::printf("usage: %s <sounds-dir>\n", argv[0]);
        return 2;
    }
    QTemporaryDir dataDir, fakeDir;
    if (!dataDir.isValid() || !fakeDir.isValid()) return 2;
    g_countPath = fakeDir.path() + QStringLiteral("/count");
    qputenv("GLASS_CLOCK_DATA_DIR", dataDir.path().toLocal8Bit());
    qputenv("GLASS_ALARM_SOUND_DIR", argv[1]);
    qunsetenv("GLASS_ALARM_SOUND");
    qputenv("PATH", fakeDir.path().toLocal8Bit());
    // Starts fine, fails at once: no audio server / dead sink.
    expect(writePlayer(fakeDir.path(), "exit 3\n"),
           "write failing paplay");

    ClockBackend backend;
    expect(backend.error().isEmpty(), "no error at start");

    backend.playTimerSound();
    expect(waitFor([&] { return !backend.error().isEmpty(); }),
           "timer ring: nonzero exit surfaces an error");
    expect(backend.error().contains(QStringLiteral("exited")),
           "timer ring: error says the player exited");
    pump(700);
    expect(procChildren(backend) == 0,
           "timer ring: failing player is not respawned");
    expect(runCount() == 1,
           "timer ring: failing player ran exactly once, no spin");

    backend.previewTimerSound();
    expect(waitFor([&] {
               return backend.error().contains(QStringLiteral("exited"))
                      && procChildren(backend) == 0;
           }),
           "timer preview: nonzero exit error, no leaked proc");
    expect(runCount() == 2, "timer preview: player ran once more");

    backend.previewAlarmSound();
    expect(waitFor([&] {
               return backend.error().contains(QStringLiteral("exited"))
                      && procChildren(backend) == 0;
           }),
           "alarm preview: nonzero exit error, no leaked proc");
    expect(runCount() == 3, "alarm preview: player ran once more");

    // Crash exit is a failure too, never a clean preview.
    expect(writePlayer(fakeDir.path(), "kill -SEGV $$\n"),
           "write crashing paplay");
    backend.previewAlarmSound();
    expect(waitFor([&] {
               return !backend.error().isEmpty()
                      && procChildren(backend) == 0;
           }),
           "alarm preview: crash exit surfaces an error");

    // A working player afterwards: state cleared, not wedged,
    // clean finish leaves no error.
    expect(writePlayer(fakeDir.path(), "exit 0\n"),
           "write working paplay");
    backend.previewAlarmSound();
    expect(waitFor([&] { return procChildren(backend) == 0; }),
           "alarm preview: working player finishes, proc cleaned");
    expect(backend.error().isEmpty(),
           "alarm preview: working player clears the error");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
