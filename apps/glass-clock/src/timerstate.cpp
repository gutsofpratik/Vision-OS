#include "timerstate.h"
#include <cmath>

namespace TimerState {
namespace {
double num(const QVariantMap& m, const char* key) {
    const double v = m.value(QLatin1String(key)).toDouble();
    return std::isfinite(v) ? v : 0;
}
QVariantMap cleared() {
    return {{QStringLiteral("running"), false},
            {QStringLiteral("finished"), false},
            {QStringLiteral("totalSeconds"), 0},
            {QStringLiteral("remainingMs"), 0.0},
            {QStringLiteral("endAtMs"), 0.0},
            {QStringLiteral("label"), QString()}};
}
} // namespace

QVariantMap sanitize(const QVariantMap& stored, double nowMs) {
    int total = stored.value(QStringLiteral("totalSeconds")).toInt();
    if (total <= 0) return cleared();
    if (total > kMaxTotalSeconds) total = kMaxTotalSeconds;
    const double totalMs = double(total) * 1000.0;
    bool running = stored.value(QStringLiteral("running")).toBool();
    bool finished = stored.value(QStringLiteral("finished")).toBool();
    double remaining = num(stored, "remainingMs");
    double endAt = num(stored, "endAtMs");
    QString label = stored.value(QStringLiteral("label"))
                        .toString().trimmed();
    if (label.size() > kMaxLabelChars)
        label = label.left(kMaxLabelChars);
    if (finished) {
        // Finished is terminal until the user clears/starts over;
        // keep the end so relaunch can age the report honestly.
        running = false;
        remaining = 0;
        if (endAt < 0) endAt = 0;
    } else if (running) {
        if (endAt > nowMs) {
            remaining = endAt - nowMs;
            if (remaining > totalMs) {
                // Clock moved backwards (or junk end): never show
                // more than the total, re-anchor the end to it.
                remaining = totalMs;
                endAt = nowMs + remaining;
            }
        } else if (endAt > 0) {
            // Expired while Clock was closed (or exactly now).
            running = false;
            finished = true;
            remaining = 0;
        } else {
            // Missing end while running: re-anchor from the
            // stored remaining instead of losing the timer.
            if (remaining < 0) remaining = 0;
            if (remaining > totalMs) remaining = totalMs;
            if (remaining <= 0) {
                running = false;
                finished = true;
                endAt = nowMs;
            } else {
                endAt = nowMs + remaining;
            }
        }
    } else {
        // Paused: exact remaining, clamped to the total; a paused
        // timer at zero is finished, not resumable-from-nothing.
        endAt = 0;
        if (remaining < 0) remaining = 0;
        if (remaining > totalMs) remaining = totalMs;
        if (remaining <= 0) finished = true;
    }
    return {{QStringLiteral("running"), running},
            {QStringLiteral("finished"), finished},
            {QStringLiteral("totalSeconds"), total},
            {QStringLiteral("remainingMs"), remaining},
            {QStringLiteral("endAtMs"), endAt},
            {QStringLiteral("label"), label}};
}

QVariantMap make(bool running, bool finished, int totalSeconds,
                 double remainingMs, double endAtMs,
                 const QString& label, double nowMs) {
    return sanitize({{QStringLiteral("running"), running},
                     {QStringLiteral("finished"), finished},
                     {QStringLiteral("totalSeconds"), totalSeconds},
                     {QStringLiteral("remainingMs"), remainingMs},
                     {QStringLiteral("endAtMs"), endAtMs},
                     {QStringLiteral("label"), label}},
                    nowMs);
}

} // namespace TimerState
