// Burst harness: the pure BurstPlan rules always; the backend
// integration (missing-device burst, clamp, idle cancel, count-1
// delegation) when built with BURST_WITH_BACKEND, which needs
// QtMultimedia. No camera is required either way — the integration
// cases prove the honest no-device paths, not capture itself.
#include "burst.h"
#include <QCoreApplication>
#include <cstdio>
#ifdef BURST_WITH_BACKEND
#include "backend.h"
#include <QElapsedTimer>
#include <QGuiApplication>
#endif

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failures++;
}

int main(int argc, char* argv[]) {
#ifdef BURST_WITH_BACKEND
    QGuiApplication app(argc, argv);
#else
    QCoreApplication app(argc, argv);
#endif
    using namespace BurstPlan;

    // Count rules.
    check(!isBurst(0) && !isBurst(1) && isBurst(2) && isBurst(20),
          "isBurst: 1 is a still, 2+ is a burst");
    check(clampCount(1) == 2 && clampCount(5) == 5
              && clampCount(100) == 30 && clampCount(-3) == 2,
          "clampCount bounds to 2..30");

    // Interval ladder: snap, cycle, labels, remaining wait.
    check(snapIntervalMs(0) == 0 && snapIntervalMs(-5) == 0
              && snapIntervalMs(500) == 500
              && snapIntervalMs(700) == 500
              && snapIntervalMs(800) == 1000
              && snapIntervalMs(3000) == 2000
              && snapIntervalMs(4000) == 5000
              && snapIntervalMs(7500) == 10000
              && snapIntervalMs(99999) == 10000,
          "snapIntervalMs snaps to the ladder");
    check(nextIntervalMs(0) == 500 && nextIntervalMs(500) == 1000
              && nextIntervalMs(1000) == 2000
              && nextIntervalMs(2000) == 5000
              && nextIntervalMs(5000) == 10000
              && nextIntervalMs(10000) == 0,
          "nextIntervalMs cycles the ladder past 2s");
    check(intervalLabel(0) == QStringLiteral("Fastest")
              && intervalLabel(500) == QStringLiteral("0.5s")
              && intervalLabel(1000) == QStringLiteral("1s")
              && intervalLabel(2000) == QStringLiteral("2s")
              && intervalLabel(5000) == QStringLiteral("5s")
              && intervalLabel(10000) == QStringLiteral("10s"),
          "intervalLabel words");
    check(waitMs(0, 0) == 0 && waitMs(1000, 0) == 1000
              && waitMs(1000, 400) == 600 && waitMs(1000, 1000) == 0
              && waitMs(1000, 5000) == 0 && waitMs(500, -50) == 500,
          "waitMs counts capture time toward the interval");
    check(waitingText(3, 10, 1000)
              == QStringLiteral("Burst 3 of 10 · every 1s")
              && waitingText(3, 10, 0)
                     == QStringLiteral("Burst 3 of 10")
              && waitingText(1, 5, 10000)
                     == QStringLiteral("Burst 1 of 5 · every 10s"),
          "waitingText states the spacing only when spaced");

    // Frame naming sorts in capture order.
    check(frameSuffix(1, 5) == QStringLiteral(" Burst 1")
              && frameSuffix(3, 10) == QStringLiteral(" Burst 03")
              && frameSuffix(10, 10) == QStringLiteral(" Burst 10")
              && frameSuffix(7, 20) == QStringLiteral(" Burst 07"),
          "frameSuffix zero-pads to the total's width");

    // Stop decisions.
    check(next(0, 10, false, 0) == Next::Continue, "next: continue");
    check(next(10, 10, false, 0) == Next::Finished, "next: finished");
    check(next(10, 10, true, 0) == Next::Finished,
          "next: cancel after last frame is finished, not cancelled");
    check(next(4, 10, true, 0) == Next::Cancelled, "next: cancelled");
    check(next(4, 10, false, 2) == Next::Continue,
          "next: two failures still continue");
    check(next(4, 10, false, 3) == Next::TooManyFailures,
          "next: three consecutive failures stop");

    // Words the UI shows.
    check(progressText(3, 10) == QStringLiteral("Burst 3 of 10")
              && progressText(99, 10) == QStringLiteral("Burst 10 of 10"),
          "progressText clamps to the total");
    check(summaryText(10, 10, Next::Finished)
              .contains(QStringLiteral("saved 10")),
          "summary: complete burst");
    check(summaryText(7, 10, Next::Finished)
              .contains(QStringLiteral("7 of 10")),
          "summary: finished with dropped frames says so");
    check(summaryText(4, 10, Next::Cancelled)
              .contains(QStringLiteral("cancelled: 4 of 10")),
          "summary: cancelled states saved count");
    check(summaryText(1, 10, Next::TooManyFailures)
              .contains(QStringLiteral("1 of 10")),
          "summary: failure stop states saved count");

#ifdef BURST_WITH_BACKEND
    CameraBackend backend;
    // Idle cancel is a no-op, not a state change.
    backend.cancelBurst();
    check(!backend.burstActive(), "backend: idle cancelBurst is a no-op");

    // Qt-only device with no live preview: immediate honest status.
    backend.captureBurst(QString(), 5);
    check(!backend.burstActive() && !backend.capturing()
              && !backend.status().isEmpty(),
          "backend: burst with no live camera refuses plainly");

    // Missing V4L2 node: count clamps to 30, the worker reports the
    // open failure, nothing is saved, state settles.
    backend.captureBurst(QStringLiteral("/dev/video-burst-nonexistent"),
                         100);
    check(backend.burstTotal() == 30, "backend: burst count clamps to 30");
    QElapsedTimer wait;
    wait.start();
    while (backend.burstActive() && wait.elapsed() < 5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    check(!backend.burstActive() && !backend.capturing(),
          "backend: missing-device burst settles");
    check(backend.burstSaved() == 0 && backend.burstPaths().isEmpty(),
          "backend: missing-device burst saves nothing");
    check(backend.status().contains(QStringLiteral("Cannot open")),
          "backend: missing-device status names the failure");

    // Count 1 delegates to a single still (same missing-device path).
    backend.captureBurst(QStringLiteral("/dev/video-burst-nonexistent"), 1);
    check(!backend.burstActive(), "backend: count 1 is not a burst");
    wait.restart();
    while (backend.capturing() && wait.elapsed() < 5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    check(!backend.capturing()
              && backend.status().contains(QStringLiteral("Cannot open")),
          "backend: count 1 still reports the device failure");
#endif

    std::printf(failures ? "BURST TEST FAILED (%d)\n" : "BURST TEST OK\n",
                failures);
    return failures ? 1 : 0;
}
