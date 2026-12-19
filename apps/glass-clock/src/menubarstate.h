#pragma once
#include <QVariantMap>
#include <QString>

// Stopwatch/timer menu-bar presence, app side. The shell's menu
// bar reads the shared store ~/.config/GlassOS/glass-ui.conf
// (QSettings "GlassOS"/"glass-ui", the same store Sleep Focus
// drives via focus/*) and re-reads it live on change. Clock and
// glass-alarmd publish clock/menuBar* keys there whenever the
// stopwatch/timer state changes; the shell reader
// (shell/qml/MenuBar.qml) renders them beside the clock —
// ticking text from the anchor, plus, for a stopwatch with
// laps, "2 laps · last 0:35 · 0:12" (count, last lap, current
// lap ticking locally), hidden for a timer or no laps.
//
// Published keys (flat, focus/* style):
//   clock/menuBarVisible       bool
//   clock/menuBarKind          "timer" | "stopwatch" | ""
//   clock/menuBarText          "4:59" at publish time
//   clock/menuBarLabel         timer label, "" for stopwatch
//   clock/menuBarAccessibleText  spoken form at publish time
//   clock/menuBarRunning       bool
//   clock/menuBarFinished      bool (timer reached zero)
//   clock/menuBarAnchorMs      timer end / stopwatch anchor
//                              epoch ms, 0 when paused/finished
//   clock/menuBarBaseMs        remaining (timer) / elapsed
//                              (stopwatch) ms at publish time
//   clock/menuBarUpdatedAtMs   publish epoch ms
//   clock/menuBarTotalSeconds  timer total, 0 for stopwatch
//   clock/menuBarLapCount      stopwatch laps taken, else 0
//   clock/menuBarLastLapMs     newest lap duration, else 0
//   clock/menuBarLapsTotalMs   elapsed at the newest lap
//                              (current lap = elapsed - this)
// A reader ticks locally from the anchor (timer: end - now,
// stopwatch: now - anchor) instead of the app rewriting the
// store every second; textAt() below is that recompute, shared
// so the contract is testable from this side. Anchors stay
// truthful while both Clock and the daemon are dead: a running
// timer past its end reads finished, a running stopwatch keeps
// counting from its anchor.
namespace MenuBarState {

struct Snapshot {
    bool visible = false;
    QString kind; // "timer" | "stopwatch" | ""
    bool running = false;
    bool finished = false;
    QString text; // "4:59" / "1:02:03" at publish time
    QString label;
    QString accessibleText;
    qint64 anchorMs = 0;
    qint64 baseMs = 0;
    qint64 updatedAtMs = 0;
    int totalSeconds = 0;
    int lapCount = 0;
    qint64 lastLapMs = 0;
    qint64 lapsTotalMs = 0;
};

// Decide what the menu bar should show from the persisted
// stopwatch/timer maps (settings.json shapes; stored data is
// never trusted — junk clamps or hides). A timer (running,
// paused with time left, or finished until dismissed) wins over
// the stopwatch, as on macOS; a reset stopwatch and no timer
// hide the item.
Snapshot snapshot(const QVariantMap& stopwatch,
                  const QVariantMap& timer, qint64 nowMs);

// "M:SS" under an hour, "H:MM:SS" above. Timer remaining rounds
// up (4:59.2 left reads 5:00, matching the timer pane's ceil
// decomposition); stopwatch elapsed rounds down.
QString formatDurationMs(qint64 ms, bool ceilSecond);

// Flat clock/menuBar* values for the shared store.
QVariantMap storeValues(const Snapshot& snap);

// Reader-side recompute: the text a menu bar should show at
// nowMs given published store values ("" when hidden).
QString textAt(const QVariantMap& values, qint64 nowMs);

// Reader-side current-lap recompute: milliseconds into the
// lap now running (elapsed - lapsTotal, ticking from the
// anchor like textAt), or -1 when the item is not a visible
// stopwatch. With no laps yet the current lap is the whole
// elapsed time.
qint64 currentLapMsAt(const QVariantMap& values, qint64 nowMs);

// Write the snapshot to the shared store, touching only keys
// whose value actually changed (semantic state, not the
// ticking text), so a 30 s daemon evaluate never churns the
// file the shell watches. Returns true when anything changed.
bool publish(const Snapshot& snap);

} // namespace MenuBarState
