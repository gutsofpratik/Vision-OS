#pragma once
#include <QString>

// Burst-mode rules, kept pure (QtCore only) so the harness can prove
// them without a camera or QtMultimedia: how many frames a burst may
// ask for, the spacing between frames, how frames are named, when a
// burst stops, and the exact progress/summary words the UI shows.
// The backend owns the actual
// capture (QImageCapture chain or one V4L2 stream); this header owns
// the decisions both routes share, so they cannot drift apart.
namespace BurstPlan {

// A burst is 2..30 frames. 1 (or less) is a single still, not a
// burst; the cap keeps a held shutter from filling Pictures.
inline constexpr int kMinFrames = 2;
inline constexpr int kMaxFrames = 30;
// Consecutive frame failures that end a burst early: one dropped
// frame is retried by simply moving on, three in a row means the
// device is gone or wedged and further attempts only stall.
inline constexpr int kMaxConsecutiveFailures = 3;

inline int clampCount(int requested) {
    return qBound(kMinFrames, requested, kMaxFrames);
}
inline bool isBurst(int requested) { return requested >= kMinFrames; }

// Frame spacing: a fixed ladder, 0 = as fast as the camera delivers
// (the historic behaviour). A positive interval is the minimum time
// between frame starts, so a slow capture never gets extra delay
// piled on top -- waitMs() is what remains once the previous frame's
// own capture time is counted. Requests snap to the nearest rung.
inline constexpr int kIntervalLadderMs[] = {0, 500, 1000, 2000,
                                            5000, 10000};
inline int snapIntervalMs(int requested) {
    int best = 0;
    for (int rung : kIntervalLadderMs)
        if (qAbs(requested - rung) <= qAbs(requested - best)) best = rung;
    return requested <= 0 ? 0 : best;
}
inline int nextIntervalMs(int current) {
    const int snapped = snapIntervalMs(current);
    for (int rung : kIntervalLadderMs)
        if (rung > snapped) return rung;
    return 0;
}
inline QString intervalLabel(int intervalMs) {
    switch (snapIntervalMs(intervalMs)) {
    case 0: return QStringLiteral("Fastest");
    case 500: return QStringLiteral("0.5s");
    case 1000: return QStringLiteral("1s");
    case 2000: return QStringLiteral("2s");
    case 5000: return QStringLiteral("5s");
    default: return QStringLiteral("10s");
    }
}
// Milliseconds still to wait before the next frame may start, given
// how long ago the previous frame started. Never negative; a frame
// that already took longer than the interval waits not at all.
inline int waitMs(int intervalMs, qint64 elapsedSinceFrameStartMs) {
    const qint64 wait = qint64(snapIntervalMs(intervalMs))
        - qMax<qint64>(0, elapsedSinceFrameStartMs);
    return int(qMax<qint64>(0, wait));
}

// File-name suffix for frame `index` (1-based) of `total`, zero
// padded to the width of the total so a burst sorts in capture
// order in Files/Photos: " Burst 03" of 10, " Burst 3" of 5.
inline QString frameSuffix(int index, int total) {
    const int width = QString::number(qMax(total, 1)).size();
    return QStringLiteral(" Burst ")
        + QString::number(qMax(index, 1)).rightJustified(width, QLatin1Char('0'));
}

enum class Next { Continue, Finished, Cancelled, TooManyFailures };

// Decide after `attempted` of `total` frames. Cancellation wins over
// finishing only when frames remain — cancelling after the last
// frame landed is a finished burst, and the summary says so.
inline Next next(int attempted, int total, bool cancelRequested,
                 int consecutiveFailures) {
    if (attempted >= total) return Next::Finished;
    if (cancelRequested) return Next::Cancelled;
    if (consecutiveFailures >= kMaxConsecutiveFailures)
        return Next::TooManyFailures;
    return Next::Continue;
}

// Live progress pill: "Burst 3 of 10" (frames attempted so far).
inline QString progressText(int attempted, int total) {
    return QStringLiteral("Burst %1 of %2")
        .arg(qBound(0, attempted, total)).arg(total);
}

// Progress while a spaced burst waits for its next frame: the same
// count, plus the spacing so the pause reads as chosen, not stuck.
inline QString waitingText(int attempted, int total, int intervalMs) {
    if (snapIntervalMs(intervalMs) == 0)
        return progressText(attempted, total);
    return progressText(attempted, total)
        + QStringLiteral(" · every ") + intervalLabel(intervalMs);
}

// End-of-burst status. Always states how many of the requested
// frames actually saved; a cancelled or failed burst never reads
// like a complete one.
inline QString summaryText(int saved, int total, Next ended) {
    switch (ended) {
    case Next::Finished:
        return saved == total
            ? QStringLiteral("Burst saved %1 photos to Pictures.").arg(saved)
            : QStringLiteral("Burst finished: %1 of %2 photos saved.")
                  .arg(saved).arg(total);
    case Next::Cancelled:
        return QStringLiteral("Burst cancelled: %1 of %2 photos saved. "
                              "Saved photos stay in Pictures.")
            .arg(saved).arg(total);
    case Next::TooManyFailures:
        return QStringLiteral("Burst stopped after repeated capture "
                              "failures: %1 of %2 photos saved.")
            .arg(saved).arg(total);
    case Next::Continue:
        break;
    }
    return progressText(saved, total);
}

} // namespace BurstPlan
