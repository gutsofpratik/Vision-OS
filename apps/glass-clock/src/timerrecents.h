#pragma once
#include <QString>
#include <QVariantList>

// Timer Recents (macOS Clock grammar): the last few timers actually
// started, newest first, so a repeated 12-minute "Pasta" is one tap
// instead of re-typing h/m/s. Pure logic, no I/O: the backend owns
// persistence (settings.json "timerRecents"), this owns the rules —
// stored data is never trusted, duplicates collapse, the list is
// capped, and nonsense durations/labels are dropped, not shown.
// A recent is a QVariantMap {seconds:int, label:QString}.
namespace TimerRecents {

inline constexpr int kMaxRecents = 6;
inline constexpr int kMaxSeconds = 24 * 3600; // a day; fields cap below this
inline constexpr int kMaxLabel = 60;

// Trimmed, single-line, length-capped label ("" stays "").
QString cleanLabel(const QString& label);

// Sanitise a stored list: valid durations only, cleaned labels,
// first occurrence wins (newest first), capped at kMaxRecents.
QVariantList sanitize(const QVariantList& stored);

// Record a started timer at the front. Same duration + same label
// (case-insensitive) moves to the front instead of duplicating;
// the same duration with a different label is a different recent.
// Invalid durations return the sanitised list unchanged.
QVariantList record(const QVariantList& stored, int seconds,
                    const QString& label);

// Remove one recent (duration + case-insensitive label match).
QVariantList remove(const QVariantList& stored, int seconds,
                    const QString& label);

} // namespace TimerRecents
