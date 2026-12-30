#!/usr/bin/env python3
"""Gen743 CC-close -> Spotlight black-stall harness.

Gate FAIL (vm-gate10): CC painted by 40 s (ageMs 0.78 s
at hold), arrow/Esc paint lagged a step, Esc2 +
desktop-click closed CC (overlay=0), then black in
every frame: Spotlight never became "search", core
ageMs 56 -> 324 s monotonic, exposed=0, reconfigs=2,
PID stable, cursor moving. Damage-only recovery had
no escalation left: proof + both reconfigure damages
unanswered, watch re-damaged on backoff forever.

Fix pinned here: overlay-close damage + fresh proof
cycle when frames are stale at close; black-stall
stage 1 cycles the menubar surface at 60 s frame
age (proof + reconfigure unanswered, no overlay --
the none-exposed branch is unreachable under
overlay/locked/fullscreen); stage 2 exits for
supervisor restart at 150 s after an unanswered
cycle. Healthy/static/overlay cases stay stage 0.
"""
import pathlib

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

check("close-damage helper", "presentCloseDamageDue" in panel
      and "kPresentCloseDamageStaleMs = 5000" in panel)
check("black-stage helper", "presentBlackStallStage" in panel
      and "kPresentBlackCycleStaleMs = 60000" in panel
      and "kPresentBlackRestartStaleMs = 150000" in panel)
check("close transition wired",
      "prevOverlayOpen && !overlayOpen" in main
      # Gen746 click-storm: close damage is the budgeted
      # menubar proof, no longer unbounded all-core
      # remapCore (wallpaper repaint debt per close).
      and "overlay closed with stale frames" in main
      and "presentCloseDamageBudgetDue" in main)
check("fresh proof cycle at close",
      "proofIssues = 0" in main
      and "issueProof()" in main)
check("cycle is menubar hide/show",
      "cycling menubar surface" in main
      and "cs->w->hide()" in main and "cs->w->show()" in main)
check("restart exit gated on stage 2",
      "blackStage == 2" in main
      and "QCoreApplication::exit(1)" in main)
check("stage only when ever presented",
      "const int blackStage = ever" in main)
# Overlay/locked/fullscreen return before the
# none-exposed branch that computes blackStage.
check("overlay return precedes black stage",
      main.index("if (overlayOpen) {")
      < main.index("presentBlackStallStage("))
check("locked return precedes black stage",
      main.index("if (locked) {")
      < main.index("presentBlackStallStage("))
check("swap clears cycle bookkeeping",
      "blackCycleCount = 0" in main)

# Mirror of presentBlackStallStage (paneldata.h).
def stage(newest, proof, unans_reconf, last_cycle,
          cycles, now):
    if newest <= 0 or proof <= 0 or newest >= proof \
            or unans_reconf < 1:
        return 0
    age = now - newest
    if age >= 150000 and cycles >= 1 and last_cycle > 0 \
            and now - last_cycle >= 60000:
        return 2
    if age >= 60000 and (last_cycle <= 0
            or now - last_cycle >= 300000):
        return 1
    return 0

T = 1_000_000  # last swap
# Gate timeline: proof at +15 s, reconfigure at +92 s
# (unanswered=1), still black after.
check("gate +45s reconfigure: keep damaging",
      stage(T, T + 15000, 1, 0, 0, T + 45000) == 0)
check("gate +60s: cycle menubar",
      stage(T, T + 15000, 1, 0, 0, T + 60000) == 1)
check("gate +90s after cycle: no re-cycle (budget)",
      stage(T, T + 15000, 2, T + 60000, 1,
            T + 90000) == 0)
check("gate +150s cycle unanswered: restart",
      stage(T, T + 15000, 2, T + 60000, 1,
            T + 150000) == 2)
check("healthy static desktop: no stage",
      stage(T, T + 15000, 0, 0, 0, T + 300000) == 0)
check("proof answered by swap: no stage",
      stage(T + 20000, T + 15000, 1, 0, 0,
            T + 300000) == 0)
check("no proof issued: no stage",
      stage(T, 0, 1, 0, 0, T + 300000) == 0)
check("restart needs a prior cycle",
      stage(T, T + 15000, 2, 0, 0, T + 150000) == 1)
check("cycle budget 5 min",
      stage(T, T + 15000, 2, T + 60000, 1,
            T + 419000) == 2)  # restart wins past 150 s

# Mirror of presentCloseDamageDue.
def close_due(newest, now):
    return newest > 0 and now - newest >= 5000
check("close with fresh frame: no damage",
      not close_due(T, T + 1000))
check("close with stale frame: damage",
      close_due(T, T + 5600))

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
