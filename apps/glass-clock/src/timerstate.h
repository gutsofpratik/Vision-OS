#pragma once
#include <QVariantMap>

// Timer persistence: closing Clock used to lose a running or
// paused timer (session-only QML state, and the UI said so). The
// state now lives in settings.json "timer" and a running timer
// keeps counting while the app is closed, anchored to its
// wall-clock end time (endAtMs, epoch milliseconds). glass-alarmd
// rings a running timer at its end even while Clock is closed
// (same missed-window rules as alarms); without the daemon a
// timer that expires while closed is reported as finished on
// relaunch, never silently dropped and never rung hours late. Pure logic, no I/O: the
// backend owns persistence, this owns the rules -- stored data is
// never trusted, remaining can never exceed the total, and a
// clock that moved backwards re-anchors instead of inventing
// extra time.
// State: {running, finished, totalSeconds, remainingMs, endAtMs,
//         label}; totalSeconds <= 0 means no timer (cleared).
namespace TimerState {

// A week is the longest timer the fields can honestly express;
// anything stored beyond it is junk, not a real countdown.
inline constexpr int kMaxTotalSeconds = 7 * 24 * 3600;
inline constexpr int kMaxLabelChars = 80;

// Sanitise a stored/constructed state against "now" (epoch ms).
// Running with a future end recomputes remaining from the end
// (clamped to the total, re-anchoring the end when the clock
// moved back); running past its end becomes finished with the
// end preserved, so the UI can tell "just finished" from
// "finished while closed". Paused keeps its exact remaining.
// A finished state stays finished until explicitly cleared.
QVariantMap sanitize(const QVariantMap& stored, double nowMs);

// Build + sanitise a state from live values (QML save path).
QVariantMap make(bool running, bool finished, int totalSeconds,
                 double remainingMs, double endAtMs,
                 const QString& label, double nowMs);

} // namespace TimerState
