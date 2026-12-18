#pragma once
#include <QString>

// Burst-mode rules, kept pure (QtCore only) so the harness can prove
// them without a camera or QtMultimedia: how many frames a burst may
// ask for, how frames are named, when a burst stops, and the exact
// progress/summary words the UI shows. The backend owns the actual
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
