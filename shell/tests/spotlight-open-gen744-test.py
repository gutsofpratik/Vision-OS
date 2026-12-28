#!/usr/bin/env python3
"""Gen744 Spotlight-open black harness.

Gate FAIL (vm-gate11, tip b8b7bfc3): CC close fixed
(Esc2 ageMs 68 ms, exposed=1, desktop click clean),
then Spotlight click (1006,14) -> black in every
frame, overlay never "search" (samples ageMs 61.5 ->
111.5 s, exposed=0, reconfigs 0->1), recovery only
at the ~120 s menubar-cycle stage; storm wedge
identical. Last core swap predated the click, so
Search mapped, blacked the output, and was gone
before the first overlay sample.

Roots pinned here:
1. Outside-close could kill a panel that had never
   presented a frame (activation race, 250 ms),
   cancelling its watchdog + overlay truth.
2. Present-watch polled overlay every 2 s; an
   open+self-close between ticks left no close
   transition, so close-damage never fired.
3. Proven-wedge stages (proof + reconfigure damage
   both unanswered; healthy swaps answered <8 s in
   the same gate) waited 90/120/240 s.
4. An unpresented panel held core recovery deferred
   forever while open.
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
qml = read("shell/qml/Main.qml")
state = read("shell/qml/ShellState.qml")

# 1. Unpresented-panel outside-close protection.
check("unpresented guard in outside timer",
      "var unpresented = root._panelOpenMs[id]" in qml
      and "&& !unpresented" in qml
      and "< 20000" in qml)
check("first frame clears openMs (guard lifts)",
      "function panelFrameSwapped(id)" in qml
      and "_panelOpenMs[id] = 0" in qml)

# 2. Latched panel edge.
check("ShellState latches panel edge",
      "property double openPanelEdgeMs: 0" in state
      and "openPanelEdgeMs = Date.now()" in state)
check("edge helpers in paneldata",
      "presentPanelEdgeChanged" in panel
      and "presentEdgeDamageDue" in panel)
check("main reads latched edge",
      '"openPanelEdgeMs"' in main
      and "presentEdgeDamageDue(" in main
      and "lastPanelEdgeMs = panelEdgeMs" in main)
check("edge-open resets proof backoff",
      "edgeChanged && overlayOpen" in main)

# 3. Faster proven-wedge stages.
check("reconfigure stale 40s",
      "kPresentReconfigureStaleMs = 40000" in panel)
check("cycle stale 60s",
      "kPresentBlackCycleStaleMs = 60000" in panel)
check("restart stale 150s",
      "kPresentBlackRestartStaleMs = 150000" in panel)
check("overlay return still precedes black stage",
      main.index("if (overlayOpen) {")
      < main.index("presentBlackStallStage("))

# 4. Unpresented panel bound.
check("watchdog closes unpresented panel at 60s",
      "elapsed > 60000" in qml
      and 'ShellState.closePanel(id, "watchdog")' in qml)

# Mirror of presentEdgeDamageDue / presentBlackStallStage.
def edge_due(edge, last, overlay, newest, now):
    return last >= 0 and edge > 0 and edge != last \
        and not overlay and newest > 0 \
        and now - newest >= 5000

def stage(newest, proof, unans, last_cycle, cycles, now):
    if newest <= 0 or proof <= 0 or newest >= proof \
            or unans < 1:
        return 0
    age = now - newest
    if age >= 150000 and cycles >= 1 and last_cycle > 0 \
            and now - last_cycle >= 60000:
        return 2
    if age >= 60000 and (last_cycle <= 0
            or now - last_cycle >= 300000):
        return 1
    return 0

T = 1_000_000  # last core swap, ~15 s before spot click
# Gate timeline, new stages: proof +15 s, reconfig
# damage at +40 s, cycle at +60 s (was +120 s).
check("gate +40s reconfig: keep damaging",
      stage(T, T + 15000, 1, 0, 0, T + 40000) == 0)
check("gate +60s: cycle (recovery bound halved)",
      stage(T, T + 15000, 1, 0, 0, T + 60000) == 1)
check("gate +111s old sample: already cycled",
      stage(T, T + 15000, 1, T + 60000, 1,
            T + 111000) == 0)
check("cycle unanswered +150s: restart",
      stage(T, T + 15000, 2, T + 60000, 1,
            T + 150000) == 2)
check("healthy static: proof answered, no stage",
      stage(T + 20000, T + 15000, 1, 0, 0,
            T + 300000) == 0)
check("no reconfig unanswered: no cycle",
      stage(T, T + 15000, 0, 0, 0, T + 300000) == 0)

# Missed transition: open+close between ticks.
check("missed edge, closed, stale: damage",
      edge_due(5000, 4000, False, T, T + 15000))
check("missed edge, still open: no close damage",
      not edge_due(5000, 4000, True, T, T + 15000))
check("no edge change: no damage",
      not edge_due(4000, 4000, False, T, T + 15000))
check("first observation never fires",
      not edge_due(5000, -1, False, T, T + 15000))
check("edge with fresh frame: no damage",
      not edge_due(5000, 4000, False, T, T + 1000))
check("boot edge 0: no damage",
      not edge_due(0, 0, False, T, T + 15000))

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
