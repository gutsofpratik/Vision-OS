#pragma once
// Panel data layer, pure half (panel rebuild Dec 22 2026,
// Pratik: "panel system pura hata ke fresh banao").
//
// The new panel host binds ONLY to cached properties on the
// System singleton (systemcontroller.h, "PANEL DATA API"
// block). Every probe behind those properties is async
// (QProcess / D-Bus, never waitForFinished on the GUI
// thread), every slice carries the epoch-ms it last landed,
// background refresh is >=60 s with failure backoff, and
// panel-open refresh is on-demand + coalesced. This header
// holds the parts with no I/O -- tool-output parsers, the
// backoff/staleness policy, and the present-watch decision
// (main.cpp) -- so shell/tests/panel-data-test.cpp can prove
// them without a session, NetworkManager, or BlueZ.
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>
#include <algorithm>

namespace GlassPanel {

// --- Refresh policy -------------------------------------------
// A slice is stale once its cache is older than this; the
// background timer (60 s) refreshes only stale slices, and
// panel-open refresh skips slices fresher than the coalesce
// window, so hammering panels can never spawn a probe storm.
inline constexpr qint64 kStaleMs = 60000;
inline constexpr qint64 kCoalesceMs = 10000;
// Explicit user scans (Wi-Fi rescan / Bluetooth discovery)
// are radio-waking: at most one per this window per kind.
inline constexpr qint64 kScanCoalesceMs = 30000;

inline bool isStale(qint64 updatedAtMs, qint64 nowMs) {
    // A timestamp in the future means the wall clock stepped
    // backwards (NTP/RTC correction) after the slice landed:
    // the cache cannot be aged, so treat it as stale and let
    // one refresh re-stamp it on the new clock. Without this
    // the slice stayed "fresh" for the whole skew.
    return updatedAtMs <= 0 || nowMs < updatedAtMs
        || nowMs - updatedAtMs >= kStaleMs;
}
inline qint64 ageMs(qint64 updatedAtMs, qint64 nowMs) {
    return updatedAtMs <= 0 ? -1 : qMax<qint64>(0, nowMs - updatedAtMs);
}
// Failure backoff: after `failures` consecutive failed probes
// of one slice, wait 60 s, 120 s, 240 s, then cap at 300 s
// before the background timer tries that slice again. A
// panel-open (on-demand) refresh always may try once the
// coalesce window passed -- the user is looking at it -- but
// it re-arms the same backoff on failure.
inline qint64 backoffMs(int failures) {
    if (failures <= 0) return 0;
    qint64 wait = kStaleMs;
    for (int i = 1; i < failures && wait < 300000; ++i)
        wait = qMin<qint64>(wait * 2, 300000);
    return wait;
}
inline bool backgroundDue(qint64 updatedAtMs, qint64 lastTryMs,
                          int failures, qint64 nowMs) {
    if (!isStale(updatedAtMs, nowMs)) return false;
    if (failures > 0 && lastTryMs > 0 && lastTryMs <= nowMs
            && nowMs - lastTryMs < backoffMs(failures))
        return false;
    return true;
}
inline bool onDemandDue(qint64 lastTryMs, qint64 nowMs) {
    // Same clock-step guard as isStale: a future last-try
    // must not coalesce panel-open refreshes away until the
    // clock catches up with it.
    return lastTryMs <= 0 || nowMs < lastTryMs
        || nowMs - lastTryMs >= kCoalesceMs;
}

// --- nmcli terse parsing --------------------------------------
// `nmcli -t` escapes ':' and '\\' inside fields with a
// backslash (SSIDs may contain both).
inline QStringList splitTerseLine(const QString& line) {
    QStringList fields;
    QString cur;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (c == QLatin1Char('\\') && i + 1 < line.size()) {
            cur += line.at(++i);
            continue;
        }
        if (c == QLatin1Char(':')) {
            fields.append(cur);
            cur.clear();
            continue;
        }
        cur += c;
    }
    fields.append(cur);
    return fields;
}

// SSIDs / Bluetooth names below are radio-attacker text and
// keep literal '<'/'>': every QML consumer must render them
// Text.PlainText, or AutoText parses an <img src=...> name
// and fetches it on panel open (security batch706).
// `nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY device wifi list`
// -> [{ssid, signal 0..100, security, active, secured}].
// Hidden (empty-SSID) rows are dropped (nothing to tap),
// duplicate SSIDs keep the strongest/active row, active
// first then signal descending -- the macOS Wi-Fi menu order.
inline QVariantList parseWifiList(const QString& out) {
    QVariantList rows;
    for (const QString& line
            : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList f = splitTerseLine(line);
        if (f.size() < 4) continue;
        const QString ssid = f.at(1);
        if (ssid.trimmed().isEmpty()) continue;
        const bool active = f.at(0).trimmed() == QLatin1String("*");
        const int signal = qBound(0, f.at(2).trimmed().toInt(), 100);
        const QString security = f.at(3).trimmed();
        bool merged = false;
        for (QVariant& v : rows) {
            QVariantMap row = v.toMap();
            if (row.value(QStringLiteral("ssid")).toString() != ssid)
                continue;
            if (active || (!row.value(QStringLiteral("active")).toBool()
                    && signal
                        > row.value(QStringLiteral("signal")).toInt())) {
                row[QStringLiteral("signal")] = signal;
                row[QStringLiteral("security")] = security;
                row[QStringLiteral("secured")]
                    = !security.isEmpty()
                        && security != QLatin1String("--");
            }
            if (active) row[QStringLiteral("active")] = true;
            v = row;
            merged = true;
            break;
        }
        if (merged) continue;
        rows.append(QVariantMap{
            {QStringLiteral("ssid"), ssid},
            {QStringLiteral("signal"), signal},
            {QStringLiteral("security"), security},
            {QStringLiteral("secured"),
             !security.isEmpty() && security != QLatin1String("--")},
            {QStringLiteral("active"), active}});
    }
    std::sort(rows.begin(), rows.end(),
              [](const QVariant& a, const QVariant& b) {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        const bool aa = ma.value(QStringLiteral("active")).toBool();
        const bool ab = mb.value(QStringLiteral("active")).toBool();
        if (aa != ab) return aa;
        return ma.value(QStringLiteral("signal")).toInt()
            > mb.value(QStringLiteral("signal")).toInt();
    });
    return rows;
}

// `bluetoothctl devices [Paired|Connected]` lines:
// "Device AA:BB:CC:DD:EE:FF Name With Spaces".
// -> [{address, name}]; malformed lines dropped.
inline QVariantList parseBluetoothDevices(const QString& out) {
    QVariantList rows;
    for (const QString& raw
            : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString line = raw.trimmed();
        if (!line.startsWith(QLatin1String("Device "))) continue;
        const QString rest = line.mid(7).trimmed();
        const int sp = rest.indexOf(QLatin1Char(' '));
        const QString address
            = sp < 0 ? rest : rest.left(sp);
        if (address.count(QLatin1Char(':')) != 5) continue;
        const QString name
            = sp < 0 ? address : rest.mid(sp + 1).trimmed();
        bool dup = false;
        for (const QVariant& v : rows)
            if (v.toMap().value(QStringLiteral("address")).toString()
                    == address) {
                dup = true;
                break;
            }
        if (!dup)
            rows.append(QVariantMap{
                {QStringLiteral("address"), address},
                {QStringLiteral("name"),
                 name.isEmpty() ? address : name}});
    }
    return rows;
}

// `wpctl get-volume @DEFAULT_AUDIO_SINK@`:
// "Volume: 0.45" / "Volume: 0.45 [MUTED]". -1 = unparsable.
inline int parseWpctlVolume(const QString& out, bool* muted) {
    if (muted) *muted = out.contains(QLatin1String("[MUTED]"));
    const QStringList parts
        = out.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.size() < 2) return -1;
    bool ok = false;
    const double v = parts.at(1).toDouble(&ok);
    if (!ok) return -1;
    return qBound(0, qRound(v * 100), 100);
}

// --- Present-watch decision (main.cpp) ------------------------
// Black-on-app-close (Photos/Store close -> black >3 min,
// shell kill restored): the heartbeat proves the GUI timer
// ticks, not that any surface presents. A wedged render
// thread / stale layer surface therefore blacked the desktop
// forever while the supervisor saw a healthy heartbeat.
// Proof: periodically request a menubar repaint; a healthy
// window answers with frameSwapped (verified: update()
// swaps even with an unchanged scene). Missed proofs first
// remap the wallpaper surface (force recomposite), and only
// after repeated misses across remaps does the shell exit
// for the supervisor restart Pratik had to do by hand.
// Dec 27 gen731.1: present-watch never restarts the shell.
// It runs on the GUI thread, so ticking proves the GUI
// heartbeat advances; exposed=0 + no-swap is the normal
// painted layer-shell state, and exit(1) on it was the
// crash-on-any-overlay. Remap-only; the supervisor
// hang-kill owns restarting a genuinely wedged GUI.
enum class PresentAction { None, Remap };
inline PresentAction presentWatchStep(int consecutiveMisses) {
    if (consecutiveMisses <= 0) return PresentAction::None;
    return PresentAction::Remap;
}
// Black-desktop P0 (Dec 25 QEMU gen726.1/727.1): the watch
// above only ever proved the MENUBAR, on a 30 s tick checked
// the tick after, and stood down forever while the menubar
// was not exposed -- so a black wallpaper/output with a
// swapping menubar, and the VT-return black (nothing exposed),
// both ran forever with shell+kwin alive. The watch now
// tracks frameSwapped per core surface (wallpaper/menubar/
// dock): a surface with no swap for kPresentStaleMs gets a
// proof update(); no swap within kPresentProofDeadlineMs of
// that proof is one stall (remap with forced damage, restart
// on the third). No core surface exposed at all for
// kPresentNoneExposedGraceMs (and no fullscreen app owning
// the output) is the VT-return shape: remap, never restart
// on that signal alone (overview/fullscreen legitimately
// hide surfaces; the exposed-surface proof path still
// escalates to restart when surfaces are exposed but wedged).
inline constexpr qint64 kPresentTickMs = 2000;
inline constexpr qint64 kPresentStaleMs = 5000;
inline constexpr qint64 kPresentProofDeadlineMs = 10000;
inline constexpr qint64 kPresentNoneExposedGraceMs = 20000;
// Boot-blank P0 (Pratik VMware Dec 26 21:23 IST: blank
// screen, cursor stuck at the left edge, no desktop; QEMU
// boot1 reproduced black+cursor-top-left for minutes and
// the session log showed present-watch remapping forever
// with kwin reporting no outputs). Two holes made that
// state permanent: (1) remap reset the frame clock, so a
// surface that NEVER swapped looked freshly painted;
// (2) the none-exposed path remapped forever and never
// escalated to the supervisor restart that is the proven
// recovery. Escalation is gated on NO SWAP AT ALL (not
// merely exposed=0, which QEMU reports even while painted
// and swapping, gen728.1), so a painted desktop never
// restart-loops, and a first paint that never arrives
// restarts the shell instead of blacking forever.
inline constexpr qint64 kPresentFirstPaintDeadlineMs = 120000;
inline bool presentFirstPaintStalled(qint64 watchStartMs,
                                     bool everSwapped,
                                     qint64 nowMs,
                                     bool fullscreenApp) {
    return !fullscreenApp && !everSwapped
        && watchStartMs > 0
        && nowMs - watchStartMs
               >= kPresentFirstPaintDeadlineMs;
}
inline bool presentNoSwapStall(qint64 newestFrameMs,
                               qint64 nowMs,
                               bool fullscreenApp) {
    return !fullscreenApp && newestFrameMs > 0
        && nowMs - newestFrameMs
               >= kPresentNoneExposedGraceMs;
}
// Dialog-open guard (Pratik Dec 26 21:39 IST: shell
// "crashing on every other second by opening any dialog"):
// a proof stall counted during a dialog/panel animation
// remaps (hide/show) the core surfaces under the open
// overlay, and the third stall exit(1)s -- to the user
// that IS a crash on dialog open. While an overlay owns
// the screen the watch defers stall counting, bounded so
// a genuinely black screen still recovers.
inline constexpr qint64 kPresentOverlayDeferMaxMs = 60000;
inline bool presentOverlayDefers(qint64 overlaySinceMs,
                                 qint64 nowMs) {
    return overlaySinceMs > 0
        && nowMs - overlaySinceMs
               < kPresentOverlayDeferMaxMs;
}
inline bool presentProofDue(qint64 lastFrameMs, qint64 proofMs,
                            qint64 nowMs) {
    return proofMs == 0
        && nowMs - lastFrameMs >= kPresentStaleMs;
}
inline bool presentStalled(qint64 lastFrameMs, qint64 proofMs,
                           qint64 nowMs) {
    return proofMs > 0 && lastFrameMs < proofMs
        && nowMs - proofMs >= kPresentProofDeadlineMs;
}
// Frame-delivery persistence (gen735 VM gate FAIL,
// Dec 27): desktop painted once, then black through
// overlays/apps/click storm, present ageMs to 435s,
// exposed=0, stalls=0, PID stable. The gen734 rule
// "exposed=0 + no-swap earns NO action" made that
// permanent: proof was only issued to exposed
// surfaces, and overlay-open stood the watch down
// completely, so once frame callbacks stopped nothing
// ever re-drove a commit. exposed=0 is indeed the
// normal painted layer-shell state -- but a painted
// desktop answers a damage proof with a swap (clock,
// hover, any damage), while a black one does not.
// So: proof damage is issued on staleness alone,
// exposed or not, overlay or not (damage is harmless
// under an overlay; no remap, no exit). Only a proof
// unanswered past the deadline AND a newest-frame
// age past 90s (healthy idle samples were 7-44s)
// escalates to a layer reconfigure -- re-commit
// anchors/layer/exclusive-zone so KWin sends a fresh
// configure and Qt re-exposes, WITHOUT hide/show
// unmapping the surface into black. Budgeted 60s,
// never an exit: black persistence is bounded at
// ~2 min instead of unbounded.
inline constexpr qint64 kPresentProofStaleMs = 15000;
inline constexpr qint64 kPresentReconfigureStaleMs = 40000;
inline constexpr qint64 kPresentReconfigureBudgetMs = 60000;
inline bool presentProofStale(qint64 newestFrameMs,
                              qint64 nowMs) {
    return newestFrameMs > 0
        && nowMs - newestFrameMs >= kPresentProofStaleMs;
}
inline bool presentReconfigureDue(qint64 newestFrameMs,
                                  qint64 proofMs,
                                  qint64 lastReconfigureMs,
                                  qint64 nowMs) {
    return proofMs > 0 && newestFrameMs < proofMs
        && nowMs - proofMs >= kPresentProofDeadlineMs
        && nowMs - newestFrameMs
               >= kPresentReconfigureStaleMs
        && nowMs - lastReconfigureMs
               >= kPresentReconfigureBudgetMs;
}
// Gen736: reconfigs= climbed to 6 with no paint -- each
// reconfigure re-commits layer anchors/zones for all
// core surfaces, i.e. fresh main-thread layout work for
// a compositor that is already hanging and dropping
// input/cursor updates. Two unanswered reconfigures
// prove that path is not recovering; after that the
// budget backs off to 5 min so recovery attempts stop
// feeding the hang. A swap answering resets the count
// (main.cpp), so a recovered desktop reconfigures at
// the fast budget again if it ever stalls anew.
inline constexpr qint64 kPresentReconfigureBackoffMs = 300000;
inline bool presentReconfigureDueBackoff(
        qint64 newestFrameMs, qint64 proofMs,
        qint64 lastReconfigureMs, qint64 nowMs,
        int unansweredReconfigures) {
    const qint64 budget = unansweredReconfigures >= 2
        ? kPresentReconfigureBackoffMs
        : kPresentReconfigureBudgetMs;
    return proofMs > 0 && newestFrameMs < proofMs
        && nowMs - proofMs >= kPresentProofDeadlineMs
        && nowMs - newestFrameMs
               >= kPresentReconfigureStaleMs
        && nowMs - lastReconfigureMs >= budget;
}
// Gen742 gate FAIL (paint/present root): proof re-issue
// was unbounded -- past the 10 s deadline EVERY 2 s
// present-watch tick re-damaged the menubar until a swap
// answered or the 90 s remap fired, then the cycle
// repeated. Each damage is a full surface raster +
// shm commit + KWin llvmpipe blend of the alpha stack;
// when one composite takes longer than the 2 s tick
// (TCG/bochs, load 4-6 on 2 vCPUs) the recovery itself
// enqueues repaint debt faster than the compositor
// drains it, so CC/Spotlight/app first frames queue
// behind core proof repaints and ageMs grows monotonic
// (45-260 s, exposed=0, black Dock/storm, apps 0/22).
// Bound in-flight proof: one damage in flight, re-issue
// only after a doubling backoff (10/20/40/80/160 s,
// cap 300 s). A swap answering resets the count
// (main.cpp), so a recovered desktop proofs fast again.
// While an overlay is open its own first frame is the
// delivery that matters; core proof defers to 30 s
// staleness so it never competes with panel first paint.
inline constexpr qint64 kPresentProofReissueBaseMs = 10000;
inline constexpr qint64 kPresentProofReissueCapMs = 300000;
inline constexpr qint64 kPresentOverlayProofStaleMs = 30000;
inline qint64 presentProofReissueIntervalMs(int issues) {
    qint64 interval = kPresentProofReissueBaseMs;
    for (int i = 1; i < issues
             && interval < kPresentProofReissueCapMs; ++i)
        interval *= 2;
    return interval < kPresentProofReissueCapMs
        ? interval : kPresentProofReissueCapMs;
}
inline bool presentProofReissueDue(qint64 proofMs,
                                   qint64 lastIssueMs,
                                   int issues,
                                   qint64 newestFrameMs,
                                   qint64 nowMs) {
    return proofMs > 0 && lastIssueMs > 0 && issues > 0
        && newestFrameMs < proofMs
        && nowMs - lastIssueMs
               >= presentProofReissueIntervalMs(issues);
}
// Gen743 gate FAIL (CC-close -> Spotlight black stall):
// CC painted (ageMs 0.78 s at hold), Esc/desktop-click
// closed it, then the screen went black and NEVER
// recovered -- overlay=0 (Spotlight never became
// "search"), core ageMs grew monotonic 56 -> 324 s,
// exposed=0, reconfigs=2, shell PID stable, cursor
// moving. Damage-only recovery is a terminal state
// here: proof damage (menubar) and both reconfigure
// damages (all core) went unanswered, and the watch
// had no escalation left -- it re-damaged on backoff
// forever behind a black screen. Two bounded levers,
// neither of which can fire on a healthy desktop:
//  * Overlay-close damage: the close transition is
//    when core surfaces come out from under a panel;
//    if frames are already stale then, damage all
//    core ONCE and start a fresh proof cycle instead
//    of inheriting the overlay period's backoff
//    (proof issued under CC could otherwise sit in
//    10/20/40 s re-issue backoff while black).
//  * Black-stall stages: age >= 120 s with proof AND
//    a reconfigure damage unanswered (screen already
//    black, no overlay -- main.cpp only calls this
//    from the none-exposed branch, which overlay /
//    locked / fullscreen all return before) cycles
//    the menubar surface hide/show once per 5 min to
//    force a fresh layer-shell map/configure/expose;
//    age >= 240 s after a cycle also went unanswered
//    exits for supervisor shell restart.
// Gen744 gate: CC-close damage works (ageMs 68 ms,
// exposed=1) but Spotlight open blacked the output,
// overlay never read "search", ageMs 61 -> 111 s and
// recovery waited for the 120 s cycle (storm wedge
// identical). The stages work; they are simply too
// slow to be the user-visible path, and healthy core
// swaps in the same gate answered in <8 s (CC close,
// Dock hover) -- proof+reconfigure both unanswered
// is proven wedge, not slow paint. Thresholds now:
// reconfigure damage at 40 s frame age (was 90),
// menubar cycle at 60 s (was 120), restart at 150 s
// (was 240). A healthy static desktop answers the
// menubar proof with a swap and never reaches any
// stage; overlay/locked/fullscreen still return
// before the stage computation. Hide/show
//    and exit were both black/crash generators when
//    fired on healthy static desktops (gen731/734);
//    here they are gated behind minutes of proven
//    no-frame-delivery, where the screen is already
//    black and damage has demonstrably failed.
inline constexpr qint64 kPresentCloseDamageStaleMs = 5000;
inline bool presentCloseDamageDue(qint64 newestFrameMs,
                                  qint64 nowMs) {
    return newestFrameMs > 0
        && nowMs - newestFrameMs
               >= kPresentCloseDamageStaleMs;
}
// Gen746 click-storm black (agent03 gen746 gate: storm
// 10/20 black, dock-hover black, Spotlight black, app
// click black, PID stable, reconfigs climbing): the
// gen743 close damage above was UNBOUNDED and damaged
// ALL core surfaces, wallpaper included. In a VM frames
// are almost always >=5 s stale, so every panel close
// -- and a click storm is dozens of open/close edges --
// forced a full-screen wallpaper software repaint
// (1.02 Mpx raster + shm commit + KWin llvmpipe blend,
// the exact all-core damage gen740 proved is a
// storm-black generator and removed from the proof).
// Each repaint queued behind the last: repaint debt,
// ageMs monotonic, black output, recovery stages
// maturing on damage the watch itself caused. The
// close transition only needs a delivery proof, and
// one small surface swapping proves it (gen740):
// close damage is now the menubar proof, budgeted so
// a storm of closes cannot re-damage faster than the
// proof deadline. The budget clock is separate from
// the proof-issue clock, which panel-open edges reset
// (gen744) -- resetting it must not re-arm close
// damage inside the same storm.
inline constexpr qint64 kPresentCloseDamageBudgetMs = 10000;
inline bool presentCloseDamageBudgetDue(
        qint64 lastCloseDamageMs, qint64 nowMs) {
    return lastCloseDamageMs <= 0
        || nowMs - lastCloseDamageMs
               >= kPresentCloseDamageBudgetMs;
}
// Same root, escalation half: remapCore (proof-stall /
// reconfigure / first-paint damage) also damaged the
// wallpaper every time. Once the wallpaper has
// presented, its buffer is in KWin and recomposites
// without client damage; re-rastering it only feeds
// the debt above. Damage it only while it has never
// presented (first paint genuinely needs the commit).
inline bool presentDamageIncludesWallpaper(
        bool wallpaperEverSwapped) {
    return !wallpaperEverSwapped;
}
// Gen744 Spotlight-open: the 2 s poll can miss a panel
// that opens and self-closes between ticks, so the
// close transition above never fires. ShellState
// latches every openPanel edge (wall-clock ms); main.cpp
// passes the latched value + last seen value here --
// change detection only, clocks never mixed. A missed
// edge with the overlay now closed and frames stale
// earns the same close damage; a missed edge with the
// overlay open earns a fresh proof cycle instead of
// inheriting backoff. First observation (lastSeen < 0)
// never fires: boot state is not a transition.
inline bool presentPanelEdgeChanged(double edgeMs,
                                    double lastSeenEdgeMs) {
    return lastSeenEdgeMs >= 0 && edgeMs > 0
        && edgeMs != lastSeenEdgeMs;
}
inline bool presentEdgeDamageDue(double edgeMs,
                                 double lastSeenEdgeMs,
                                 bool overlayOpen,
                                 qint64 newestFrameMs,
                                 qint64 nowMs) {
    return presentPanelEdgeChanged(edgeMs, lastSeenEdgeMs)
        && !overlayOpen
        && presentCloseDamageDue(newestFrameMs, nowMs);
}
inline constexpr qint64 kPresentBlackCycleStaleMs = 60000;
inline constexpr qint64 kPresentBlackCycleBudgetMs = 300000;
inline constexpr qint64 kPresentBlackRestartStaleMs = 150000;
inline constexpr qint64 kPresentBlackRestartAfterCycleMs = 60000;
// 0 = keep damaging, 1 = cycle menubar surface,
// 2 = exit for supervisor restart.
inline int presentBlackStallStage(qint64 newestFrameMs,
                                  qint64 proofMs,
                                  int unansweredReconfigures,
                                  qint64 lastCycleMs,
                                  int cycleCount,
                                  qint64 nowMs) {
    if (newestFrameMs <= 0 || proofMs <= 0
            || newestFrameMs >= proofMs
            || unansweredReconfigures < 1)
        return 0;
    const qint64 age = nowMs - newestFrameMs;
    if (age >= kPresentBlackRestartStaleMs
            && cycleCount >= 1 && lastCycleMs > 0
            && nowMs - lastCycleMs
                   >= kPresentBlackRestartAfterCycleMs)
        return 2;
    if (age >= kPresentBlackCycleStaleMs
            && (lastCycleMs <= 0
                || nowMs - lastCycleMs
                       >= kPresentBlackCycleBudgetMs))
        return 1;
    return 0;
}
inline bool presentNoneExposedStall(qint64 noneExposedSinceMs,
                                    qint64 nowMs,
                                    bool fullscreenApp) {
    return !fullscreenApp && noneExposedSinceMs > 0
        && nowMs - noneExposedSinceMs
               >= kPresentNoneExposedGraceMs;
}

} // namespace GlassPanel
