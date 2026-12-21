// Harness for Clock timer/preview player FailedToStart handling
// (backend.cpp). A player resolved by soundPlayerCommand() can
// vanish / become unexecutable before QProcess::start() runs;
// QProcess then emits errorOccurred(FailedToStart) and NO finished().
// That must clear the proc + ring deadline and surface an honest
// error, never leak the QProcess and silently pretend to ring.
// Usage: player-failedtostart-test <sounds-dir>
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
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
    // processEvents() alone does not deliver DeferredDelete; the
    // real app's event loop does, so flush it explicitly here.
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
static bool writePlayer(const QString& dir, const QByteArray& body) {
    QFile f(dir + QStringLiteral("/paplay"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(body);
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
    qputenv("GLASS_CLOCK_DATA_DIR", dataDir.path().toLocal8Bit());
    qputenv("GLASS_ALARM_SOUND_DIR", argv[1]);
    qunsetenv("GLASS_ALARM_SOUND");
    // Only the fake player is resolvable: paplay is tried first.
    qputenv("PATH", fakeDir.path().toLocal8Bit());
    // Resolvable (executable) but cannot start: interpreter gone,
    // the same FailedToStart a vanished player produces.
    expect(writePlayer(fakeDir.path(),
                       "#!/nonexistent-glass-clock/player\n"),
           "write unstartable paplay");

    ClockBackend backend;
    expect(backend.error().isEmpty(), "no error at start");

    backend.playTimerSound();
    expect(waitFor([&] { return !backend.error().isEmpty(); }),
           "timer ring: FailedToStart surfaces an error");
    expect(backend.error().contains(QStringLiteral("could not start")),
           "timer ring: error says the player could not start");
    expect(waitFor([&] { return procChildren(backend) == 0; }),
           "timer ring: failed proc is not leaked");

    backend.previewTimerSound();
    expect(waitFor([&] {
               return backend.error().contains(
                          QStringLiteral("could not start"))
                      && procChildren(backend) == 0;
           }),
           "timer preview: FailedToStart error, no leaked proc");

    backend.previewAlarmSound();
    expect(waitFor([&] {
               return backend.error().contains(
                          QStringLiteral("could not start"))
                      && procChildren(backend) == 0;
           }),
           "alarm preview: FailedToStart error, no leaked proc");

    // A working player afterwards: state was cleared, not wedged,
    // and a clean finish leaves no error and no proc behind.
    expect(writePlayer(fakeDir.path(), "#!/bin/sh\nexit 0\n"),
           "write working paplay");
    backend.previewAlarmSound();
    expect(waitFor([&] { return procChildren(backend) == 0; }),
           "alarm preview: working player finishes, proc cleaned");
    expect(backend.error().isEmpty(),
           "alarm preview: working player clears the error");

    // Ringing with a long-running player, then dismiss.
    expect(writePlayer(fakeDir.path(),
                       "#!/bin/sh\nexec /bin/sleep 5\n"),
           "write long-running paplay");
    backend.playTimerSound();
    expect(waitFor([&] {
               const auto procs = backend.findChildren<QProcess*>(
                   QString(), Qt::FindDirectChildrenOnly);
               return procs.size() == 1
                      && procs.first()->state() == QProcess::Running;
           }),
           "timer ring: working player is running");
    expect(backend.error().isEmpty(), "timer ring: no error while ringing");
    backend.stopTimerSound();
    expect(waitFor([&] { return procChildren(backend) == 0; }),
           "timer ring: stop clears the proc");

    // And a failure after a success still reports honestly.
    expect(writePlayer(fakeDir.path(),
                       "#!/nonexistent-glass-clock/player\n"),
           "rewrite unstartable paplay");
    backend.playTimerSound();
    expect(waitFor([&] {
               return backend.error().contains(
                          QStringLiteral("could not start"))
                      && procChildren(backend) == 0;
           }),
           "timer ring after success: FailedToStart error, no leak");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
