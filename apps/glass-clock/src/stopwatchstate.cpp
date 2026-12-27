#include "stopwatchstate.h"
#include <cmath>

namespace StopwatchState {
namespace {
double num(const QVariantMap& m, const char* key) {
    const double v = m.value(QLatin1String(key)).toDouble();
    return std::isfinite(v) ? v : 0;
}
} // namespace

QVariantMap sanitize(const QVariantMap& stored, double nowMs) {
    bool running = stored.value(QStringLiteral("running")).toBool();
    double elapsed = num(stored, "elapsedMs");
    double anchor = num(stored, "anchorMs");
    if (elapsed < 0) elapsed = 0;
    if (elapsed > kMaxElapsedMs) elapsed = kMaxElapsedMs;
    if (running) {
        if (anchor > 0 && nowMs >= anchor) {
            elapsed = nowMs - anchor;
            if (elapsed >= kMaxElapsedMs) {
                // A month-long run freezes at the cap instead of
                // growing without bound on every launch.
                elapsed = kMaxElapsedMs;
                running = false;
                anchor = 0;
            }
        } else {
            // Missing/future anchor (clock moved back): keep the
            // stored elapsed, re-anchor from now.
            anchor = nowMs - elapsed;
        }
    } else {
        anchor = 0;
    }
    QVariantList laps;
    double prevTotal = -1;
    for (const QVariant& v
         : stored.value(QStringLiteral("laps")).toList()) {
        const QVariantMap m = v.toMap();
        const double lap = num(m, "lap");
        const double total = num(m, "total");
        if (lap <= 0 || total <= 0 || lap > total || total > elapsed)
            continue;
        if (prevTotal >= 0 && total >= prevTotal) continue;
        prevTotal = total;
        laps << QVariantMap{{QStringLiteral("lap"), lap},
                            {QStringLiteral("total"), total}};
        if (laps.size() >= kMaxLaps) break;
    }
    for (int i = 0; i < laps.size(); ++i) {
        QVariantMap m = laps.at(i).toMap();
        m[QStringLiteral("n")] = int(laps.size()) - i;
        // Batch1108: totals are authoritative (lapStartMs
        // derives from the newest total), so a stored lap
        // duration contradicting its totals must not be shown
        // verbatim: lap = total - next older total, and the
        // oldest lap is its total.
        const double total =
            m.value(QStringLiteral("total")).toDouble();
        const double older = i + 1 < laps.size()
            ? laps.at(i + 1).toMap()
                  .value(QStringLiteral("total")).toDouble()
            : 0.0;
        m[QStringLiteral("lap")] = total - older;
        laps[i] = m;
    }
    double lapStart = laps.isEmpty()
        ? 0
        : laps.first().toMap().value(QStringLiteral("total")).toDouble();
    if (lapStart > elapsed) lapStart = elapsed;
    return {{QStringLiteral("running"), running},
            {QStringLiteral("elapsedMs"), elapsed},
            {QStringLiteral("anchorMs"), anchor},
            {QStringLiteral("lapStartMs"), lapStart},
            {QStringLiteral("laps"), laps}};
}

QVariantMap make(bool running, double elapsedMs, double anchorMs,
                 double lapStartMs, const QVariantList& laps,
                 double nowMs) {
    return sanitize({{QStringLiteral("running"), running},
                     {QStringLiteral("elapsedMs"), elapsedMs},
                     {QStringLiteral("anchorMs"), anchorMs},
                     {QStringLiteral("lapStartMs"), lapStartMs},
                     {QStringLiteral("laps"), laps}},
                    nowMs);
}

} // namespace StopwatchState
