#pragma once
#include <QtGlobal>

// In-app video playback rules for the viewer (the QML MediaPlayer
// owns decoding; these pure QtCore rules own the arithmetic so
// tests/videorec-test.cpp can prove them headlessly -- the
// sandbox has no camera or recorded file to play). Nothing here
// invents a duration: an unknown/zero duration clamps seeks to
// the start and never reads as "ended".
namespace VideoPlay {

// A seek target inside [0, duration]; unknown duration (<= 0,
// still loading or a stream) only allows the start.
inline qint64 clampSeek(qint64 positionMs, qint64 durationMs) {
    if (durationMs <= 0 || positionMs <= 0) return 0;
    return qMin(positionMs, durationMs);
}

// Skip by delta (the viewer's -10s/+10s and J/L): same clamp,
// so skipping past either end lands on the end, not beyond it.
inline qint64 skipTarget(qint64 positionMs, qint64 deltaMs,
                         qint64 durationMs) {
    return clampSeek(positionMs + deltaMs, durationMs);
}

// Seek-bar fill, 0..1; 0 while the duration is unknown.
inline double fraction(qint64 positionMs, qint64 durationMs) {
    if (durationMs <= 0) return 0.0;
    return qBound(0.0, double(positionMs) / double(durationMs), 1.0);
}

// At (or within a frame or two of) the end: the play button
// becomes Replay. A paused-at-start video is not ended, and an
// unknown duration never is.
inline bool isEnded(qint64 positionMs, qint64 durationMs) {
    return durationMs > 0 && positionMs >= durationMs - 250
        && positionMs > 0;
}

// Playback-rate ladder for the viewer's rate button; anything
// off-ladder (a stale value, a typo) snaps to normal speed.
inline double snapRate(double rate) {
    for (double step : {0.5, 1.0, 1.5, 2.0})
        if (qAbs(rate - step) < 0.001) return step;
    return 1.0;
}
// Viewer volume: 0..1, persisted by the backend across
// launches. Junk (NaN, a stale out-of-range value) never
// reaches the AudioOutput: NaN falls back to the default
// level, anything else clamps to the ends.
inline constexpr double kDefaultVolume = 0.9;
inline double clampVolume(double volume) {
    if (!(volume >= 0.0) && !(volume <= 1.0))
        return kDefaultVolume; // NaN
    return qBound(0.0, volume, 1.0);
}

inline double nextRate(double rate) {
    const double snapped = snapRate(rate);
    if (snapped < 1.0) return 1.0;
    if (snapped < 1.5) return 1.5;
    if (snapped < 2.0) return 2.0;
    return 0.5;
}

} // namespace VideoPlay
