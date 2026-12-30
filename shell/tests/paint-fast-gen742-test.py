#!/usr/bin/env python3
"""Gen742 paint/present-delivery root harness.

Gate FAIL (vm-gate9): login/watchdog detection PASS,
CC/Spotlight never paint (ageMs 45-106 s, exposed=0),
Dock/storm black, apps 0/22, watchdog 1.0-2.5 CPU-s
per tick, load 4-6 on 2 vCPU TCG.

Root: proof re-issue was unbounded. Past the 10 s
deadline every 2 s present-watch tick re-damaged the
menubar (full raster + shm commit + KWin llvmpipe
blend) until a swap answered; when one composite
takes longer than the tick, recovery enqueues repaint
debt faster than the compositor drains it and panel/
app first frames queue behind core proof repaints.
Overlay-open issued the same proof, competing with
the panel's own first paint. Watchdog respawned a
fresh /bin/sh every 5 s for the whole session
(1.0-1.8 CPU-s/tick logged-in under TCG).

Fix pinned here: one proof in flight with doubling
re-issue backoff (10/20/40/80/160 cap 300 s), overlay
core-proof deferred to 30 s staleness, watchdog timer
15 s (stage bounds 45/180 s unchanged). Queue timing
simulation below measures panel first-frame delay
under old vs new proof rates at TCG composite times.
"""
import pathlib, time

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)

def read(rel):
    return (ROOT / rel).read_text()

panel = read("shell/src/paneldata.h")
main = read("shell/src/main.cpp")
svc = read("shell/data/systemd/glass-greeter-watchdog.service")
wd = read("shell/data/systemd/glass-greeter-watchdog")

check("backoff helper", "presentProofReissueDue" in panel
      and "presentProofReissueIntervalMs" in panel)
check("backoff base/cap", "kPresentProofReissueBaseMs = 10000" in panel
      and "kPresentProofReissueCapMs = 300000" in panel)
check("overlay deferral const",
      "kPresentOverlayProofStaleMs = 30000" in panel)
check("main uses bounded reissue",
      "GlassPanel::presentProofReissueDue" in main)
check("no every-tick re-damage",
      "Re-damage every tick" not in main)
check("issue clock recorded",
      "lastProofIssueMs = now" in main
      and "++proofIssues" in main)
check("swap resets backoff",
      main.count("proofIssues = 0") >= 2)
check("overlay proof deferred",
      "kPresentOverlayProofStaleMs" in main)
# Gen744: resident daemon replaces timer respawn.
check("watchdog daemon 15s", "read -t 15" in wd and "--daemon" in svc)
check("watchdog boot 10s kept", "read -t 10" in wd)

# --- Queue timing simulation -------------------------
# Single compositor server, service time S per commit
# (raster+upload+blend under TCG). Core proof damages
# arrive per old/new policy; a panel first frame
# arrives at t=60 s and waits FIFO. Old: proof at
# t=0, then every 2 s tick past 10 s deadline.
# New: proof at t=0, re-issue +10/+20/+40... backoff.
def panel_delay(service, policy, horizon=180.0):
    arrivals = [0.0]
    if policy == "old":
        t = 12.0
        while t < horizon:
            arrivals.append(t); t += 2.0
    else:
        t, step = 0.0, 10.0
        while t + step < horizon:
            t += step; arrivals.append(t)
            step = min(step * 2, 300.0)
    # FIFO single server; panel arrives at 60 s.
    free = 0.0
    for a in sorted(arrivals):
        if a >= 60.0:
            break
        free = max(free, a) + service
    start = max(free, 60.0)
    return start + service - 60.0, len(arrivals)

for service in (1.0, 3.0, 6.0):
    old_d, old_n = panel_delay(service, "old")
    new_d, new_n = panel_delay(service, "new")
    print(f"service={service:.0f}s old: proofs={old_n} "
          f"panel-delay={old_d:.0f}s | new: proofs={new_n} "
          f"panel-delay={new_d:.0f}s")
    check(f"new proofs bounded @{service}s", new_n <= 6)
    check(f"panel delay bounded @{service}s",
          new_d <= 2 * service + 1)
    if service >= 3.0:
        check(f"old queue saturates @{service}s",
              old_d > 20.0)

# Backoff interval sequence mirrors paneldata.h.
def interval(issues):
    v = 10000
    for _ in range(1, issues):
        v = min(v * 2, 300000)
    return v
check("interval seq",
      [interval(i) for i in range(1, 8)]
      == [10000, 20000, 40000, 80000, 160000, 300000, 300000])

t0 = time.time()
print(f"{n - len(fails)}/{n} passed in {time.time()-t0:.2f}s")
raise SystemExit(1 if fails else 0)
