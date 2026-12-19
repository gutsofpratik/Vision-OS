// Timer persistence rules (src/timerstate.*): a running timer
// counts from its wall-clock end across a relaunch, expiry while
// closed comes back finished (end preserved), paused is exact,
// junk/clock jumps are sanitised, never invented time.
#include "timerstate.h"
#include <QCoreApplication>
#include <cstdio>
static int checks = 0, failures = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static double remaining(const QVariantMap& m) {
    return m.value(QStringLiteral("remainingMs")).toDouble();
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const double now = 1700000000000.0;
    // Paused: exact remaining + label kept, no end.
    QVariantMap m = TimerState::make(false, false, 600, 245000, 0,
                                     QStringLiteral(" Pasta "), now);
    check(remaining(m) == 245000 && !m.value("running").toBool()
              && !m.value("finished").toBool()
              && m.value("endAtMs").toDouble() == 0
              && m.value("label").toString() == QStringLiteral("Pasta"),
          "paused state exact, label trimmed");
    // Running across relaunch: remaining shrinks from the end.
    m = TimerState::sanitize(
        {{"running", true}, {"totalSeconds", 600},
         {"remainingMs", 600000.0}, {"endAtMs", now + 90000},
         {"label", QStringLiteral("Tea")}}, now);
    check(remaining(m) == 90000 && m.value("running").toBool()
              && m.value("endAtMs").toDouble() == now + 90000,
          "running timer kept counting while closed");
    // Expired while closed: finished, end preserved for ageing.
    m = TimerState::sanitize(
        {{"running", true}, {"totalSeconds", 300},
         {"remainingMs", 300000.0}, {"endAtMs", now - 3600000}},
        now);
    check(m.value("finished").toBool()
              && !m.value("running").toBool() && remaining(m) == 0
              && m.value("endAtMs").toDouble() == now - 3600000,
          "expiry while closed is finished, end preserved");
    // Finished stays finished until cleared/restarted.
    m = TimerState::sanitize(m, now + 86400000);
    check(m.value("finished").toBool() && remaining(m) == 0,
          "finished is terminal");
    // Clock moved backwards: remaining clamps to total, end
    // re-anchors -- never more time than the timer had.
    m = TimerState::sanitize(
        {{"running", true}, {"totalSeconds", 600},
         {"remainingMs", 600000.0},
         {"endAtMs", now + 3600000}}, now);
    check(remaining(m) == 600000
              && m.value("endAtMs").toDouble() == now + 600000,
          "future end clamps to total, re-anchored");
    // Missing end while running: re-anchor from stored remaining.
    m = TimerState::sanitize(
        {{"running", true}, {"totalSeconds", 600},
         {"remainingMs", 120000.0}}, now);
    check(remaining(m) == 120000 && m.value("running").toBool()
              && m.value("endAtMs").toDouble() == now + 120000,
          "missing end re-anchors");
    // Paused at/below zero is finished, not resumable.
    m = TimerState::make(false, false, 60, 0, 0, QString(), now);
    check(m.value("finished").toBool() && remaining(m) == 0,
          "paused zero is finished");
    // Paused remaining beyond total clamps.
    m = TimerState::make(false, false, 60, 999999, 0, QString(), now);
    check(remaining(m) == 60000 && !m.value("finished").toBool(),
          "paused remaining clamps to total");
    // No/invalid total clears; over-cap total clamps to a week.
    m = TimerState::make(true, false, 0, 5000, now + 5000,
                         QString(), now);
    check(m.value("totalSeconds").toInt() == 0
              && !m.value("running").toBool(),
          "zero total clears");
    m = TimerState::make(false, false,
                         TimerState::kMaxTotalSeconds + 99999,
                         1000, 0, QString(), now);
    check(m.value("totalSeconds").toInt()
              == TimerState::kMaxTotalSeconds,
          "over-cap total clamps to a week");
    // Label caps at the limit.
    m = TimerState::make(false, false, 60, 60000, 0,
                         QString(200, QLatin1Char('x')), now);
    check(m.value("label").toString().size()
              == TimerState::kMaxLabelChars,
          "label capped");
    // Fresh full timer is paused, not finished.
    m = TimerState::make(false, false, 900, 900000, 0, QString(), now);
    check(!m.value("finished").toBool() && remaining(m) == 900000,
          "fresh timer paused at full");
    std::printf("%d checks, %s\n", checks,
                failures ? "FAILURES" : "ALL PASS");
    return failures ? 1 : 0;
}
