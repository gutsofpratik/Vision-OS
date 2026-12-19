#pragma once
#include <QString>
#include <QtGlobal>
#include <cmath>

// Playback speed steps (macOS Music Controls grammar): a small
// fixed ladder, never an arbitrary float from stored settings or
// MPRIS. Pure logic; the backend owns the player + persistence.
namespace PlaybackRate {

inline const double* steps(int* count = nullptr) {
    static const double kSteps[] = {0.5, 0.75, 1.0, 1.25, 1.5, 2.0};
    if (count) *count = 6;
    return kSteps;
}

// Nearest ladder step; NaN/inf/non-positive fall back to 1x, values
// past the ends clamp to the end steps.
inline double snap(double rate) {
    if (!std::isfinite(rate) || rate <= 0) return 1.0;
    int n = 0;
    const double* s = steps(&n);
    double best = s[0];
    for (int i = 1; i < n; ++i)
        if (qAbs(rate - s[i]) < qAbs(rate - best)) best = s[i];
    return best;
}

// "0.5×" / "1×" / "1.25×" — no trailing zeros.
inline QString label(double rate) {
    QString num = QString::number(snap(rate), 'f', 2);
    while (num.endsWith(QLatin1Char('0'))) num.chop(1);
    if (num.endsWith(QLatin1Char('.'))) num.chop(1);
    return num + QStringLiteral("×");
}

} // namespace PlaybackRate
