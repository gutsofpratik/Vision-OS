#pragma once
#include <QVariantList>
#include <QVariantMap>

// Stopwatch persistence: closing Clock used to lose a running
// stopwatch and its laps (session-only QML state). The state now
// lives in settings.json "stopwatch" and a running stopwatch keeps
// counting while the app is closed, anchored to wall-clock epoch
// milliseconds (anchorMs = epoch when elapsed was 0). Pure logic,
// no I/O: the backend owns persistence, this owns the rules --
// stored data is never trusted, laps must be consistent with the
// elapsed time, and a clock that moved backwards re-anchors
// instead of showing negative or invented time.
// State: {running, elapsedMs, anchorMs, lapStartMs,
//         laps:[{n, lap, total}] newest first}
namespace StopwatchState {

inline constexpr double kMaxElapsedMs = 30.0 * 24 * 3600 * 1000;
inline constexpr int kMaxLaps = 500;

// Sanitise a stored/constructed state against "now" (epoch ms).
// A running state recomputes elapsed from its anchor (capped at
// kMaxElapsedMs, then frozen paused); an inconsistent anchor
// (missing, or in the future after a clock change) re-anchors at
// the stored elapsed. Laps beyond the elapsed time, non-positive,
// or out of order are dropped and the rest renumbered.
QVariantMap sanitize(const QVariantMap& stored, double nowMs);

// Build + sanitise a state from live values (QML save path).
QVariantMap make(bool running, double elapsedMs, double anchorMs,
                 double lapStartMs, const QVariantList& laps,
                 double nowMs);

} // namespace StopwatchState
