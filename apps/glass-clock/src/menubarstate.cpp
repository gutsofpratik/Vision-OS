#include "menubarstate.h"
#include <QSettings>
#include <cmath>

namespace MenuBarState {
namespace {
double num(const QVariantMap& m, const char* key) {
    const double v = m.value(QLatin1String(key)).toDouble();
    return std::isfinite(v) ? v : 0;
}
QString spoken(qint64 totalSeconds) {
    const qint64 h = totalSeconds / 3600;
    const qint64 m = (totalSeconds % 3600) / 60;
    const qint64 sec = totalSeconds % 60;
    auto part = [](qint64 n, const char* one, const char* many) {
        return QStringLiteral("%1 %2")
            .arg(n)
            .arg(QLatin1String(n == 1 ? one : many));
    };
    QStringList parts;
    if (h > 0) parts << part(h, "hour", "hours");
    if (m > 0) parts << part(m, "minute", "minutes");
    if (sec > 0 || parts.isEmpty())
        parts << part(sec, "second", "seconds");
    return parts.join(QStringLiteral(" "));
}
constexpr qint64 kMaxStopwatchMs = 30LL * 24 * 3600 * 1000;
// Reader-side stopwatch elapsed from published values: tick
// from the anchor while running, frozen base while paused.
qint64 stopwatchElapsedAt(const QVariantMap& values,
                          qint64 nowMs) {
    const bool running =
        values.value(QStringLiteral("clock/menuBarRunning"))
            .toBool();
    const qint64 anchor = qint64(
        values.value(QStringLiteral("clock/menuBarAnchorMs"))
            .toDouble());
    const qint64 base = qint64(
        values.value(QStringLiteral("clock/menuBarBaseMs"))
            .toDouble());
    const qint64 updated = qint64(
        values.value(QStringLiteral("clock/menuBarUpdatedAtMs"))
            .toDouble());
    qint64 elapsed = base;
    if (running && anchor > 0 && nowMs >= anchor)
        elapsed = nowMs - anchor;
    else if (running && updated > 0 && nowMs >= updated)
        elapsed = base + (nowMs - updated);
    if (elapsed < 0) elapsed = 0;
    if (elapsed > kMaxStopwatchMs) elapsed = kMaxStopwatchMs;
    return elapsed;
}
constexpr int kMaxTimerSeconds = 7 * 24 * 3600;
} // namespace

QString formatDurationMs(qint64 ms, bool ceilSecond) {
    if (ms < 0) ms = 0;
    qint64 secs = ceilSecond ? (ms + 999) / 1000 : ms / 1000;
    const qint64 h = secs / 3600;
    const qint64 m = (secs % 3600) / 60;
    const qint64 sec = secs % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3")
            .arg(h)
            .arg(m, 2, 10, QLatin1Char('0'))
            .arg(sec, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2")
        .arg(m)
        .arg(sec, 2, 10, QLatin1Char('0'));
}

Snapshot snapshot(const QVariantMap& stopwatch,
                  const QVariantMap& timer, qint64 nowMs) {
    Snapshot snap;
    snap.updatedAtMs = nowMs;
    // Timer first: running, paused with time left, or finished
    // until dismissed/cancelled (the map is cleared then).
    const int total = timer.value(QStringLiteral("totalSeconds"))
                          .toInt();
    if (total > 0 && total <= kMaxTimerSeconds) {
        const bool finished =
            timer.value(QStringLiteral("finished")).toBool();
        const bool running =
            timer.value(QStringLiteral("running")).toBool()
            && !finished;
        qint64 endAt = qint64(num(timer, "endAtMs"));
        qint64 remaining = qint64(num(timer, "remainingMs"));
        bool isFinished = finished;
        if (running && endAt > 0) {
            remaining = endAt - nowMs;
            if (remaining <= 0) {
                remaining = 0;
                isFinished = true;
            }
            if (remaining > qint64(total) * 1000) {
                // batch949: clock moved backwards (the daemon
                // feeds this the raw stored map while Clock is
                // closed). Clamping the text but publishing
                // the far-future end kept the menu bar stuck
                // at the total for the whole shift and finished
                // that late; re-anchor the end like TimerState
                // sanitize does in the app.
                remaining = qint64(total) * 1000;
                endAt = nowMs + remaining;
            }
        } else if (running && remaining > 0) {
            // Missing end while running: re-anchor from the
            // stored remaining so the published anchor is the
            // real end, not 0 (batch949, as TimerState does).
            if (remaining > qint64(total) * 1000)
                remaining = qint64(total) * 1000;
            endAt = nowMs + remaining;
        }
        if (remaining < 0) remaining = 0;
        if (remaining > qint64(total) * 1000)
            remaining = qint64(total) * 1000;
        if (isFinished || running || remaining > 0) {
            snap.visible = true;
            snap.kind = QStringLiteral("timer");
            snap.running = running && !isFinished;
            snap.finished = isFinished;
            snap.baseMs = isFinished ? 0 : remaining;
            snap.anchorMs = snap.running ? endAt : 0;
            snap.totalSeconds = total;
            snap.label = timer.value(QStringLiteral("label"))
                             .toString()
                             .trimmed()
                             .left(32);
            snap.text = formatDurationMs(snap.baseMs, true);
            const QString name = snap.label.isEmpty()
                ? QStringLiteral("Timer")
                : QStringLiteral("Timer %1").arg(snap.label);
            snap.accessibleText = isFinished
                ? name + QStringLiteral(", finished")
                : name + QStringLiteral(", ")
                      + spoken((snap.baseMs + 999) / 1000)
                      + (snap.running
                             ? QStringLiteral(" remaining")
                             : QStringLiteral(" remaining, paused"));
            return snap;
        }
    }
    // Stopwatch: running (even at 0:00, it was just started) or
    // paused with elapsed time / laps to show.
    const bool swRunning =
        stopwatch.value(QStringLiteral("running")).toBool();
    qint64 anchor = qint64(num(stopwatch, "anchorMs"));
    qint64 elapsed = qint64(num(stopwatch, "elapsedMs"));
    bool running = swRunning;
    if (running && anchor > 0 && nowMs >= anchor)
        elapsed = nowMs - anchor;
    if (elapsed < 0) elapsed = 0;
    if (elapsed >= kMaxStopwatchMs) {
        elapsed = kMaxStopwatchMs;
        running = false; // frozen at the cap, as in the app
    }
    if (running && !(anchor > 0 && nowMs >= anchor)) {
        // batch949: missing/future anchor (clock moved
        // backwards while Clock was closed; the daemon feeds
        // this the raw stored map). Publishing the future
        // anchor ticked from the stored elapsed, then jumped
        // back to 0:00 when wall time reached it. Re-anchor
        // at the stored elapsed, as StopwatchState sanitize
        // does in the app.
        anchor = nowMs - elapsed;
    }
    // Laps (newest first, {lap,total} ms): stored data is
    // never trusted — the same consistency rules as
    // stopwatchstate (positive, within elapsed, totals
    // strictly decreasing) decide what counts as a lap.
    int lapCount = 0;
    qint64 lastLapMs = 0, lapsTotalMs = 0;
    {
        qint64 prevTotal = -1;
        qint64 secondTotalMs = 0;
        for (const QVariant& v
             : stopwatch.value(QStringLiteral("laps"))
                   .toList()) {
            const QVariantMap m = v.toMap();
            const qint64 lap = qint64(num(m, "lap"));
            const qint64 total = qint64(num(m, "total"));
            if (lap <= 0 || total <= 0 || lap > total
                    || total > elapsed)
                continue;
            if (prevTotal >= 0 && total >= prevTotal) continue;
            if (lapCount == 0) lapsTotalMs = total;
            else if (lapCount == 1) secondTotalMs = total;
            prevTotal = total;
            ++lapCount;
        }
        // Batch1108: totals are authoritative, as in
        // stopwatchstate — derive the last lap from them
        // instead of publishing a stored lap field that
        // contradicts its totals.
        if (lapCount > 0)
            lastLapMs = lapsTotalMs - secondTotalMs;
    }
    if (running || elapsed > 0 || lapCount > 0) {
        snap.visible = true;
        snap.kind = QStringLiteral("stopwatch");
        snap.running = running;
        snap.baseMs = elapsed;
        snap.anchorMs = running && anchor > 0 ? anchor : 0;
        snap.text = formatDurationMs(elapsed, false);
        snap.lapCount = lapCount;
        snap.lastLapMs = lastLapMs;
        snap.lapsTotalMs = lapsTotalMs;
        snap.accessibleText =
            QStringLiteral("Stopwatch, ")
            + spoken(elapsed / 1000)
            + (running ? QStringLiteral(" elapsed, running")
                       : QStringLiteral(" elapsed, paused"));
        if (lapCount > 0)
            snap.accessibleText +=
                QStringLiteral(", %1 %2, last lap ")
                    .arg(lapCount)
                    .arg(lapCount == 1
                             ? QStringLiteral("lap")
                             : QStringLiteral("laps"))
                + spoken(lastLapMs / 1000);
    }
    return snap;
}

QVariantMap storeValues(const Snapshot& snap) {
    return {{QStringLiteral("clock/menuBarVisible"), snap.visible},
            {QStringLiteral("clock/menuBarKind"), snap.kind},
            {QStringLiteral("clock/menuBarText"), snap.text},
            {QStringLiteral("clock/menuBarLabel"), snap.label},
            {QStringLiteral("clock/menuBarAccessibleText"),
             snap.accessibleText},
            {QStringLiteral("clock/menuBarRunning"), snap.running},
            {QStringLiteral("clock/menuBarFinished"), snap.finished},
            {QStringLiteral("clock/menuBarAnchorMs"), snap.anchorMs},
            {QStringLiteral("clock/menuBarBaseMs"), snap.baseMs},
            {QStringLiteral("clock/menuBarUpdatedAtMs"),
             snap.updatedAtMs},
            {QStringLiteral("clock/menuBarTotalSeconds"),
             snap.totalSeconds},
            {QStringLiteral("clock/menuBarLapCount"),
             snap.lapCount},
            {QStringLiteral("clock/menuBarLastLapMs"),
             snap.lastLapMs},
            {QStringLiteral("clock/menuBarLapsTotalMs"),
             snap.lapsTotalMs}};
}

QString textAt(const QVariantMap& values, qint64 nowMs) {
    if (!values.value(QStringLiteral("clock/menuBarVisible"))
             .toBool())
        return QString();
    const QString kind =
        values.value(QStringLiteral("clock/menuBarKind")).toString();
    const bool running =
        values.value(QStringLiteral("clock/menuBarRunning")).toBool();
    const qint64 anchor = qint64(
        values.value(QStringLiteral("clock/menuBarAnchorMs"))
            .toDouble());
    const qint64 base = qint64(
        values.value(QStringLiteral("clock/menuBarBaseMs"))
            .toDouble());
    const qint64 updated = qint64(
        values.value(QStringLiteral("clock/menuBarUpdatedAtMs"))
            .toDouble());
    if (kind == QStringLiteral("timer")) {
        if (values.value(QStringLiteral("clock/menuBarFinished"))
                .toBool())
            return QStringLiteral("0:00");
        qint64 remaining = base;
        if (running && anchor > 0)
            remaining = anchor - nowMs;
        else if (running && updated > 0)
            remaining = base - (nowMs - updated);
        if (remaining <= 0) return QStringLiteral("0:00");
        const int total = values
                              .value(QStringLiteral(
                                  "clock/menuBarTotalSeconds"))
                              .toInt();
        if (total > 0 && remaining > qint64(total) * 1000)
            remaining = qint64(total) * 1000;
        return formatDurationMs(remaining, true);
    }
    if (kind == QStringLiteral("stopwatch"))
        return formatDurationMs(
            stopwatchElapsedAt(values, nowMs), false);
    return QString();
}

qint64 currentLapMsAt(const QVariantMap& values, qint64 nowMs) {
    if (!values.value(QStringLiteral("clock/menuBarVisible"))
             .toBool()
            || values.value(QStringLiteral("clock/menuBarKind"))
                       .toString()
                   != QStringLiteral("stopwatch"))
        return -1;
    const qint64 lapsTotal = qint64(
        values.value(QStringLiteral("clock/menuBarLapsTotalMs"))
            .toDouble());
    const qint64 current =
        stopwatchElapsedAt(values, nowMs) - qMax<qint64>(0, lapsTotal);
    return qMax<qint64>(0, current);
}

bool publish(const Snapshot& snap) {
    // Test harnesses that construct the backend against a
    // throwaway data dir must not write the real shared store.
    if (qEnvironmentVariableIsSet("GLASS_CLOCK_MENUBAR_OFF"))
        return false;
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    const QVariantMap values = storeValues(snap);
    // Semantic identity: kind/running/finished/anchor/label/
    // total, plus base only while paused or finished (a running
    // base/text/accessible tick is derived from the anchor and
    // must not rewrite the store on every evaluate).
    auto semantic = [](const QVariantMap& v) {
        QVariantMap out;
        for (const char* key :
             {"clock/menuBarVisible", "clock/menuBarKind",
              "clock/menuBarLabel", "clock/menuBarRunning",
              "clock/menuBarFinished", "clock/menuBarAnchorMs",
              "clock/menuBarTotalSeconds",
              "clock/menuBarLapCount", "clock/menuBarLastLapMs",
              "clock/menuBarLapsTotalMs"})
            out[QLatin1String(key)] = v.value(QLatin1String(key));
        if (!v.value(QStringLiteral("clock/menuBarRunning"))
                 .toBool()) {
            // Paused/finished/hidden: the frozen text is the
            // state, so it is part of the identity too.
            for (const char* key :
                 {"clock/menuBarBaseMs", "clock/menuBarText",
                  "clock/menuBarAccessibleText"})
                out[QLatin1String(key)] =
                    v.value(QLatin1String(key));
        }
        return out;
    };
    QVariantMap existing;
    for (auto it = values.constBegin(); it != values.constEnd();
         ++it)
        existing[it.key()] = shared.value(it.key());
    if (semantic(existing) == semantic(values)
        && existing.contains(
               QStringLiteral("clock/menuBarVisible"))
        && !shared.value(QStringLiteral("clock/menuBarVisible"))
                .isNull())
        return false;
    for (auto it = values.constBegin(); it != values.constEnd();
         ++it)
        if (shared.value(it.key()) != it.value())
            shared.setValue(it.key(), it.value());
    shared.sync();
    return true;
}

} // namespace MenuBarState
