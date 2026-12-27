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

    // batch949: clock moved backwards while Clock was closed.
    // The daemon feeds snapshot() the raw stored maps, so it
    // must re-anchor like StopwatchState/TimerState sanitize
    // do in the app: a future stopwatch anchor published as-is
    // ticked from the stored elapsed, then jumped back to
    // 0:00 when wall time reached the anchor; a timer end an
    // hour past its total stayed clamped at the total for the
    // whole shift instead of finishing on time.
    snap = MenuBarState::snapshot(
        stopwatch(true, 600000, now + 3600000), {}, now);
    check(snap.visible && snap.running
              && snap.text == QStringLiteral("10:00")
              && snap.anchorMs == now - 600000,
          "future stopwatch anchor re-anchors at stored elapsed");
    check(MenuBarState::textAt(MenuBarState::storeValues(snap),
                               now + 3600000)
              == QStringLiteral("1:10:00"),
          "re-anchored stopwatch never jumps back to 0:00");
    snap = MenuBarState::snapshot(
        stopwatch(true, 600000, 0), {}, now);
    check(snap.visible && snap.running
              && snap.anchorMs == now - 600000
              && MenuBarState::textAt(
                     MenuBarState::storeValues(snap),
                     now + 60000)
                     == QStringLiteral("11:00"),
          "missing stopwatch anchor re-anchors at stored elapsed");
    snap = MenuBarState::snapshot(
        {}, timer(true, false, 300, 300000, now + 3900000), now);
    check(snap.visible && snap.running && !snap.finished
              && snap.text == QStringLiteral("5:00")
              && snap.anchorMs == now + 300000,
          "timer end past total re-anchors to now + total");
    check(MenuBarState::textAt(MenuBarState::storeValues(snap),
                               now + 300000)
              == QStringLiteral("0:00"),
          "re-anchored timer finishes on time, not an hour late");
    snap = MenuBarState::snapshot(
        {}, timer(true, false, 300, 240000, 0), now);
    check(snap.visible && snap.running
              && snap.anchorMs == now + 240000
              && MenuBarState::textAt(
                     MenuBarState::storeValues(snap),
                     now + 60000)
                     == QStringLiteral("3:00"),
          "missing timer end re-anchors from stored remaining");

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

    // Stopwatch laps publish: count, last lap, laps total;
    // the reader recomputes the current lap from the anchor.
    {
        QVariantMap sw = stopwatch(true, 0, now - 90000);
        sw[QStringLiteral("laps")] = QVariantList{
            QVariantMap{{QStringLiteral("n"), 2},
                        {QStringLiteral("lap"), 35000.0},
                        {QStringLiteral("total"), 65000.0}},
            QVariantMap{{QStringLiteral("n"), 1},
                        {QStringLiteral("lap"), 30000.0},
                        {QStringLiteral("total"), 30000.0}}};
        snap = MenuBarState::snapshot(sw, {}, now);
        check(snap.visible && snap.lapCount == 2
                  && snap.lastLapMs == 35000
                  && snap.lapsTotalMs == 65000
                  && snap.accessibleText.contains(
                         QStringLiteral("2 laps, last lap")),
              "laps publish count/last/total + spoken form");
        const QVariantMap lapValues =
            MenuBarState::storeValues(snap);
        check(lapValues.value(
                      QStringLiteral("clock/menuBarLapCount"))
                          .toInt() == 2
                  && MenuBarState::currentLapMsAt(lapValues, now)
                         == 25000
                  && MenuBarState::currentLapMsAt(
                         lapValues, now + 10000) == 35000,
              "currentLapMsAt ticks from the anchor");
        // Paused: current lap frozen; timer/hidden: -1.
        QVariantMap paused = stopwatch(false, 90000, 0);
        paused[QStringLiteral("laps")] =
            sw.value(QStringLiteral("laps"));
        snap = MenuBarState::snapshot(paused, {}, now);
        check(MenuBarState::currentLapMsAt(
                  MenuBarState::storeValues(snap),
                  now + 999999) == 25000,
              "paused current lap does not tick");
        snap = MenuBarState::snapshot(
            {}, timer(true, false, 300, 300000, now + 300000),
            now);
        check(snap.lapCount == 0
                  && MenuBarState::currentLapMsAt(
                         MenuBarState::storeValues(snap), now)
                         == -1,
              "timer publishes no laps, current lap is -1");
        // Junk laps (beyond elapsed, out of order, negative)
        // are dropped, never published as real.
        QVariantMap junk = stopwatch(false, 60000, 0);
        junk[QStringLiteral("laps")] = QVariantList{
            QVariantMap{{QStringLiteral("lap"), 999999.0},
                        {QStringLiteral("total"), 999999.0}},
            QVariantMap{{QStringLiteral("lap"), -5.0},
                        {QStringLiteral("total"), 50000.0}},
            QVariantMap{{QStringLiteral("lap"), 20000.0},
                        {QStringLiteral("total"), 20000.0}},
            QVariantMap{{QStringLiteral("lap"), 10000.0},
                        {QStringLiteral("total"), 30000.0}}};
        snap = MenuBarState::snapshot(junk, {}, now);
        check(snap.lapCount == 1 && snap.lastLapMs == 20000
                  && snap.lapsTotalMs == 20000,
              "junk laps dropped by consistency rules");
        // Batch1108: the menu bar derives the last lap from
        // totals too — a stored lap field contradicting its
        // totals (1000 at total 65000 after 30000) must not be
        // spoken/published; the real last lap is 35000.
        QVariantMap inconsistent = stopwatch(false, 90000, 0);
        inconsistent[QStringLiteral("laps")] = QVariantList{
            QVariantMap{{QStringLiteral("lap"), 1000.0},
                        {QStringLiteral("total"), 65000.0}},
            QVariantMap{{QStringLiteral("lap"), 30000.0},
                        {QStringLiteral("total"), 30000.0}}};
        snap = MenuBarState::snapshot(inconsistent, {}, now);
        check(snap.lapCount == 2 && snap.lastLapMs == 35000
                  && snap.lapsTotalMs == 65000,
              "batch1108 last lap derives from totals");
        // Reader-side defences the shell lap text relies on:
        // hidden item has no current lap, a laps total past
        // the elapsed clamps the current lap at 0 (never
        // negative), and no laps means the whole elapsed is
        // the current lap.
        check(MenuBarState::currentLapMsAt(
                  MenuBarState::storeValues(
                      MenuBarState::snapshot({}, {}, now)),
                  now) == -1,
              "hidden item current lap is -1");
        QVariantMap stale = MenuBarState::storeValues(
            MenuBarState::snapshot(paused, {}, now));
        stale[QStringLiteral("clock/menuBarLapsTotalMs")] =
            999999;
        check(MenuBarState::currentLapMsAt(stale, now) == 0,
              "laps total past elapsed clamps current lap");
        snap = MenuBarState::snapshot(
            stopwatch(false, 45000, 0), {}, now);
        check(snap.lapCount == 0
                  && MenuBarState::currentLapMsAt(
                         MenuBarState::storeValues(snap), now)
                         == 45000,
              "no laps: current lap is the whole elapsed");
    }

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
    // A lap press while the stopwatch runs is a semantic
    // change even though the ticking text is anchor-derived.
    {
        QVariantMap swRun = stopwatch(true, 0, now - 90000);
        auto swSnap = MenuBarState::snapshot(swRun, {}, now);
        check(MenuBarState::publish(swSnap),
              "running stopwatch publishes");
        swRun[QStringLiteral("laps")] = QVariantList{
            QVariantMap{{QStringLiteral("lap"), 65000.0},
                        {QStringLiteral("total"), 65000.0}}};
        auto lapSnap = MenuBarState::snapshot(swRun, {},
                                              now + 1000);
        check(MenuBarState::publish(lapSnap)
                  && shared.value(
                             QStringLiteral(
                                 "clock/menuBarLapCount"))
                             .toInt() == 1,
              "lap press republishes while running");
        auto tickSnap = MenuBarState::snapshot(swRun, {},
                                               now + 2000);
        check(!MenuBarState::publish(tickSnap),
              "plain tick after a lap does not churn");
    }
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
