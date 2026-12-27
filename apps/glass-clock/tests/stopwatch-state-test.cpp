// Stopwatch persistence rules (src/stopwatchstate.*): running
// state counts from its wall-clock anchor across a relaunch,
// paused state is exact, junk laps/clock jumps are sanitised.
#include "stopwatchstate.h"
#include <QCoreApplication>
#include <cstdio>
static int checks = 0, failures = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static double elapsed(const QVariantMap& m) {
    return m.value(QStringLiteral("elapsedMs")).toDouble();
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const double now = 1700000000000.0;
    // Paused: exact elapsed + laps kept, renumbered newest first.
    QVariantMap m = StopwatchState::make(
        false, 65000, 0, 60000,
        QVariantList{QVariantMap{{"n", 9}, {"lap", 5000.0},
                                  {"total", 60000.0}},
                     QVariantMap{{"n", 9}, {"lap", 30000.0},
                                  {"total", 30000.0}}}, now);
    check(elapsed(m) == 65000 && !m.value("running").toBool()
              && m.value("anchorMs").toDouble() == 0,
          "paused state exact, no anchor");
    QVariantList laps = m.value("laps").toList();
    check(laps.size() == 2
              && laps.at(0).toMap().value("n").toInt() == 2
              && laps.at(1).toMap().value("n").toInt() == 1
              && m.value("lapStartMs").toDouble() == 60000,
          "laps kept and renumbered");
    // Running across relaunch: elapsed grows from the anchor.
    m = StopwatchState::sanitize(
        {{"running", true}, {"elapsedMs", 10000.0},
         {"anchorMs", now - 90000}, {"laps", QVariantList{}}}, now);
    check(elapsed(m) == 90000 && m.value("running").toBool()
              && m.value("anchorMs").toDouble() == now - 90000,
          "running stopwatch kept counting while closed");
    // Clock moved backwards: stored elapsed kept, re-anchored.
    m = StopwatchState::sanitize(
        {{"running", true}, {"elapsedMs", 42000.0},
         {"anchorMs", now + 3600000}, {"laps", QVariantList{}}}, now);
    check(elapsed(m) == 42000
              && m.value("anchorMs").toDouble() == now - 42000,
          "future anchor re-anchors, no invented time");
    // Missing anchor while running: same re-anchor rule.
    m = StopwatchState::sanitize(
        {{"running", true}, {"elapsedMs", 5000.0},
         {"laps", QVariantList{}}}, now);
    check(elapsed(m) == 5000
              && m.value("anchorMs").toDouble() == now - 5000,
          "missing anchor re-anchors");
    // Junk laps dropped: beyond elapsed, non-positive, out of order.
    m = StopwatchState::make(
        false, 60000, 0, 0,
        QVariantList{QVariantMap{{"lap", 1000.0}, {"total", 999999.0}},
                     QVariantMap{{"lap", -5.0}, {"total", 50000.0}},
                     QVariantMap{{"lap", 10000.0}, {"total", 40000.0}},
                     QVariantMap{{"lap", 10000.0}, {"total", 45000.0}},
                     QVariantMap{{"lap", 20000.0}, {"total", 20000.0}}},
        now);
    laps = m.value("laps").toList();
    check(laps.size() == 2
              && laps.at(0).toMap().value("total").toDouble() == 40000
              && m.value("lapStartMs").toDouble() == 40000,
          "junk/out-of-order laps dropped");
    // Batch1108: a stored lap duration that contradicts its
    // totals is not shown verbatim. Totals are authoritative
    // (lapStartMs already derives from the newest total), so
    // each lap is total minus the next older total; the oldest
    // lap is its total. Here 65000/30000 means laps 35000 and
    // 30000, whatever the stored lap fields claim.
    m = StopwatchState::make(
        false, 90000, 0, 65000,
        QVariantList{QVariantMap{{"lap", 1000.0}, {"total", 65000.0}},
                     QVariantMap{{"lap", 29999.0}, {"total", 30000.0}}},
        now);
    laps = m.value("laps").toList();
    check(laps.size() == 2
              && laps.at(0).toMap().value("lap").toDouble() == 35000
              && laps.at(1).toMap().value("lap").toDouble() == 30000,
          "batch1108 lap durations derive from totals");
    // Negative elapsed clamps; reset-shaped state stays empty.
    m = StopwatchState::make(false, -100, 0, 0, {}, now);
    check(elapsed(m) == 0 && m.value("laps").toList().isEmpty(),
          "negative elapsed clamps to reset");
    // Month-long run freezes paused at the cap.
    m = StopwatchState::sanitize(
        {{"running", true}, {"elapsedMs", 0.0},
         {"anchorMs", now - StopwatchState::kMaxElapsedMs - 1000},
         {"laps", QVariantList{}}}, now);
    check(elapsed(m) == StopwatchState::kMaxElapsedMs
              && !m.value("running").toBool(),
          "over-cap run freezes paused at cap");
    std::printf("%d checks, %s\n", checks,
                failures ? "FAILURES" : "ALL PASS");
    return failures ? 1 : 0;
}
