// Harness for src/menubarstate.*: what the menu bar should
// show for a stopwatch/timer (timer wins, finished stays until
// dismissed, junk hides/clamps), the reader-side textAt()
// recompute from published anchors, and publish() writing the
// shared glass-ui.conf store without churn on no-change ticks.
#include "menubarstate.h"
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static QVariantMap timer(bool running, bool finished, int total,
                         double remainingMs, double endAtMs,
                         const QString& label = QString()) {
    return {{QStringLiteral("running"), running},
            {QStringLiteral("finished"), finished},
            {QStringLiteral("totalSeconds"), total},
            {QStringLiteral("remainingMs"), remainingMs},
            {QStringLiteral("endAtMs"), endAtMs},
            {QStringLiteral("label"), label}};
}
static QVariantMap stopwatch(bool running, double elapsedMs,
                             double anchorMs) {
    return {{QStringLiteral("running"), running},
            {QStringLiteral("elapsedMs"), elapsedMs},
            {QStringLiteral("anchorMs"), anchorMs},
            {QStringLiteral("laps"), QVariantList()}};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const qint64 now = 1766000000000LL;

    // Nothing running: hidden.
    auto snap = MenuBarState::snapshot({}, {}, now);
    check(!snap.visible && snap.kind.isEmpty(),
          "no timer/stopwatch hides the item");
    snap = MenuBarState::snapshot(stopwatch(false, 0, 0), {}, now);
    check(!snap.visible, "reset stopwatch hides the item");

    // Running timer: ceil text, label, anchor published.
    snap = MenuBarState::snapshot(
        {}, timer(true, false, 300, 299200, now + 299200,
                  QStringLiteral("Tea")),
        now);
    check(snap.visible && snap.kind == QStringLiteral("timer")
              && snap.running && !snap.finished
              && snap.text == QStringLiteral("5:00")
              && snap.label == QStringLiteral("Tea")
              && snap.anchorMs == now + 299200
              && snap.accessibleText.contains(
                     QStringLiteral("5 minutes")),
          "running timer shows ceil remaining with label");
    // Reader ticks from the anchor without a republish.
    const QVariantMap values = MenuBarState::storeValues(snap);
    check(MenuBarState::textAt(values, now + 61200)
              == QStringLiteral("3:58"),
          "textAt ticks a running timer from its anchor");
    check(MenuBarState::textAt(values, now + 400000)
              == QStringLiteral("0:00"),
          "textAt past the end reads finished, even stale");

    // Paused timer stays visible, frozen.
    snap = MenuBarState::snapshot(
        {}, timer(false, false, 600, 75400, 0), now);
    check(snap.visible && !snap.running
              && snap.text == QStringLiteral("1:16")
              && snap.anchorMs == 0
              && snap.accessibleText.contains(
                     QStringLiteral("paused")),
          "paused timer stays visible and frozen");
    check(MenuBarState::textAt(MenuBarState::storeValues(snap),
                               now + 999999)
              == QStringLiteral("1:16"),
          "paused timer text does not tick");

    // Finished timer stays until dismissed (map cleared).
    snap = MenuBarState::snapshot(
        stopwatch(true, 5000, now - 5000),
        timer(false, true, 60, 0, now - 1000,
              QStringLiteral("Eggs")),
        now);
    check(snap.visible && snap.kind == QStringLiteral("timer")
              && snap.finished
              && snap.text == QStringLiteral("0:00"),
          "finished timer wins over a running stopwatch");
    // Running past its end (daemon/app were dead) is finished.
    snap = MenuBarState::snapshot(
        {}, timer(true, false, 60, 60000, now - 5000), now);
    check(snap.finished && !snap.running,
          "expired running timer reads finished");

    // Stopwatch running/paused, hour format, cap freeze.
    snap = MenuBarState::snapshot(
        stopwatch(true, 0, now - 3723000), {}, now);
    check(snap.visible
              && snap.kind == QStringLiteral("stopwatch")
              && snap.text == QStringLiteral("1:02:03")
              && snap.anchorMs == now - 3723000,
          "running stopwatch shows H:MM:SS from anchor");
    check(MenuBarState::textAt(MenuBarState::storeValues(snap),
                               now + 57000)
              == QStringLiteral("1:03:00"),
          "textAt ticks a running stopwatch from its anchor");
    snap = MenuBarState::snapshot(stopwatch(false, 65900, 0), {},
                                  now);
    check(snap.visible && !snap.running
              && snap.text == QStringLiteral("1:05"),
          "paused stopwatch floors elapsed");
    snap = MenuBarState::snapshot(
        stopwatch(true, 0, now - 40LL * 24 * 3600 * 1000), {},
        now);
    check(snap.visible && !snap.running
              && snap.baseMs == 30LL * 24 * 3600 * 1000,
          "month-long stopwatch freezes at the cap");

    // Junk stored data hides or clamps, never invents.
    snap = MenuBarState::snapshot(
        stopwatch(false, -5000, 0),
        timer(true, false, 99999999, 1e15, now + 1000), now);
    check(!snap.visible, "oversized timer total is junk, hidden");
    snap = MenuBarState::snapshot(
        {}, timer(false, false, 60, 999999, 0), now);
    check(snap.visible && snap.baseMs == 60000
              && snap.text == QStringLiteral("1:00"),
          "remaining clamps to the total");

    // publish(): writes the shared store once, then no churn
    // for a ticking running state; a state change writes again.
    QTemporaryDir dir;
    check(dir.isValid(), "temp config dir");
    QSettings::setPath(QSettings::NativeFormat,
                       QSettings::UserScope, dir.path());
    snap = MenuBarState::snapshot(
        {}, timer(true, false, 300, 300000, now + 300000,
                  QStringLiteral("Tea")),
        now);
    check(MenuBarState::publish(snap), "first publish writes");
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    check(shared.value(QStringLiteral("clock/menuBarVisible"))
                  .toBool()
              && shared.value(QStringLiteral("clock/menuBarKind"))
                     .toString()
                     == QStringLiteral("timer")
              && shared.value(QStringLiteral("clock/menuBarAnchorMs"))
                     .toLongLong()
                     == now + 300000,
          "published keys read back from glass-ui.conf");
    auto later = MenuBarState::snapshot(
        {}, timer(true, false, 300, 240000, now + 300000,
                  QStringLiteral("Tea")),
        now + 60000);
    check(!MenuBarState::publish(later),
          "ticking running state does not rewrite the store");
    auto done = MenuBarState::snapshot(
        {}, timer(false, true, 300, 0, now + 300000,
                  QStringLiteral("Tea")),
        now + 300000);
    check(MenuBarState::publish(done)
              && shared.value(QStringLiteral("clock/menuBarFinished"))
                     .toBool(),
          "finished transition publishes");
    auto hidden = MenuBarState::snapshot({}, {}, now + 301000);
    check(MenuBarState::publish(hidden)
              && !shared.value(QStringLiteral("clock/menuBarVisible"))
                      .toBool()
              && shared.value(QStringLiteral("clock/menuBarText"))
                     .toString()
                     .isEmpty(),
          "dismissed timer hides the item and clears text");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
