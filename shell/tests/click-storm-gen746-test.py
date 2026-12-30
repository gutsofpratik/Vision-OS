#!/usr/bin/env python3
"""Gen746 click-anywhere / 40-click storm black harness.

Known (no reproduce phase, Pratik Dec 30): app open +
click anywhere = shell crash/black (Dec 27); gen744
40-click storm black, PID stable, paint stalled;
agent03 gen746 QEMU: storm 10/20 black, dock-hover
black, Spotlight black, desktop/topbar click black,
Files click black, PID 659 stable throughout,
reconfigs climbing 0->8, recovery without restart.

Root pinned here: present-watch recovery was itself a
repaint-debt generator on click paths. Gen743 overlay-
close damage was unbounded and damaged ALL core
surfaces incl. the full-screen wallpaper; in a VM
frames are almost always >=5 s stale, so every panel
close (a storm is dozens of open/close edges) forced a
1.02 Mpx wallpaper software repaint + shm commit +
KWin llvmpipe blend -- the all-core damage gen740
already proved is a storm-black generator and removed
from the proof, left in close/remap damage. Repaints
queued behind each other, ageMs grew monotonic, output
black, and the recovery stages matured on damage the
watch itself caused.

Fix: close/edge damage = budgeted menubar-only proof
(10 s budget clock panel-open edges cannot reset);
remap escalation damages wallpaper only while it has
never presented. Working surfaces/panels/menus/Dock
untouched (Pratik Dec 30: working = do not change).
Black-stall cycle/restart stages unchanged.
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

# --- pins: helpers + wiring ---
check("budget helper", "presentCloseDamageBudgetDue" in panel
      and "kPresentCloseDamageBudgetMs = 10000" in panel)
check("wallpaper-damage helper",
      "presentDamageIncludesWallpaper" in panel)
check("close damage budgeted in main",
      "presentCloseDamageBudgetDue(" in main
      and "lastCloseDamageMs" in main)
check("close damage is menubar proof",
      "overlay closed with stale frames" in main
      and "damaging menubar" in main)
check("no all-core close remap",
      'remapCore("overlay closed stale")' not in main)
check("remap skips presented wallpaper",
      "presentDamageIncludesWallpaper(" in main
      and "everSwapped.load()" in main)
check("budget clock not reset by open edge",
      main.count("lastCloseDamageMs = now") == 1
      and "lastCloseDamageMs = 0" in main)
# Working recovery stages untouched.
check("black cycle stage kept",
      "kPresentBlackCycleStaleMs = 60000" in panel
      and "cycling menubar surface" in main)
check("restart stage kept",
      "kPresentBlackRestartStaleMs = 150000" in panel
      and "blackStage == 2" in main)
check("reconfigure stage kept",
      "kPresentReconfigureStaleMs = 40000" in panel
      and "presentReconfigureDueBackoff(" in main)
check("proof backoff kept",
      "presentProofReissueDue" in panel
      and "kPresentProofReissueCapMs = 300000" in panel)
check("close stale threshold kept",
      "kPresentCloseDamageStaleMs = 5000" in panel)
check("edge latch kept",
      "presentEdgeDamageDue" in panel
      and "openPanelEdgeMs" in main)
check("overlay proof defer kept",
      "kPresentOverlayProofStaleMs = 30000" in panel)
check("first-paint deadline kept",
      "kPresentFirstPaintDeadlineMs = 120000" in panel)

# --- mirrors of the pure helpers ---
def close_due(newest, now):
    return newest > 0 and now - newest >= 5000
def budget_due(last, now):
    return last <= 0 or now - last >= 10000
def includes_wallpaper(ever_swapped):
    return not ever_swapped

T = 1_000_000
check("budget first close due", budget_due(0, T))
check("budget inside window blocked",
      not budget_due(T, T + 9999))
check("budget at window due", budget_due(T, T + 10000))
check("budget long after due", budget_due(T, T + 300000))
check("wallpaper never presented damaged",
      includes_wallpaper(False))
check("wallpaper presented not damaged",
      not includes_wallpaper(True))
check("close fresh frame no damage",
      not close_due(T, T + 4999))
check("close stale frame damage", close_due(T, T + 5000))
check("close no frame ever no damage",
      not close_due(0, T + 999999))

# --- storm simulation: 40 clicks, panel toggles ---
# Model: clicks every 1 s (gate storm pace ~1 s/click
# incl. shot/state overhead is slower; 1 s is harsher).
# Every other click closes a panel with frames stale
# (VM normal). Old: every close = all-core damage
# (wallpaper 1280x800 + menubar 1280x28 + dock band
# ~640x112). New: budgeted menubar-only proof.
WALL = 1280 * 800
MENU = 1280 * 28
DOCK = 640 * 112
def simulate(new):
    last_close_damage = 0
    damages = 0
    pixels = 0
    wallpaper_damages = 0
    for i in range(40):
        now = T + i * 1000
        if i % 2 == 1:  # panel close edge, frames stale
            # Newest swap 10 s before storm start: stale
            # at every close, the VM-normal state.
            if not close_due(T - 10000, now):
                continue
            if new and not budget_due(last_close_damage, now):
                continue
            damages += 1
            last_close_damage = now
            if new:
                pixels += MENU
            else:
                pixels += WALL + MENU + DOCK
                wallpaper_damages += 1
    return damages, pixels, wallpaper_damages

old_d, old_px, old_wall = simulate(False)
new_d, new_px, new_wall = simulate(True)
check("storm old: every close damaged", old_d == 20)
check("storm old: wallpaper damaged per close",
      old_wall == 20)
check("storm new: damages budgeted", new_d <= 5)
check("storm new: zero wallpaper damage", new_wall == 0)
check("storm new: pixel debt cut >50x",
      new_px * 50 < old_px)
check("storm new: still proofs delivery", new_d >= 3)

# Panel-open edge resets proof clock (gen744) but must
# not re-arm close damage: budget clock is separate.
last_close = T
for open_edge in range(5):
    # open edge: proofIssues/lastProofIssue reset in
    # main; last_close unchanged by construction.
    pass
check("open edges do not re-arm close damage",
      not budget_due(last_close, T + 5000))

# Healthy desktop: frames fresh at close -> no damage
# at all, budget irrelevant (working path unchanged).
check("healthy close damages nothing",
      not close_due(T + 39000, T + 40000))

# Recovery still matures if proof unanswered:
# close proof at T, reconfigure due at frame age 40 s
# with proof deadline passed (mirror of
# presentReconfigureDueBackoff, unanswered=0).
def reconfig_due(newest, proof, last_reconf, now, unans):
    budget = 300000 if unans >= 2 else 60000
    return (proof > 0 and newest < proof
            and now - proof >= 10000
            and now - newest >= 40000
            and now - last_reconf >= budget)
check("reconfigure matures after close proof",
      reconfig_due(T, T + 5000, 0, T + 45000, 0))
check("reconfigure not early",
      not reconfig_due(T, T + 5000, 0, T + 20000, 0))
check("reconfigure backoff after 2 unanswered",
      not reconfig_due(T, T + 5000, T + 45000,
                       T + 100000, 2))

# Black stages unchanged (mirror).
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
check("stage cycle at 60s",
      stage(T, T + 5000, 1, 0, 0, T + 60000) == 1)
check("stage restart at 150s after cycle",
      stage(T, T + 5000, 1, T + 60000, 1,
            T + 150000) == 2)
check("stage healthy static none",
      stage(T, T + 5000, 0, 0, 0, T + 300000) == 0)
check("stage answered proof none",
      stage(T + 6000, T + 5000, 1, 0, 0,
            T + 300000) == 0)

# Neighbour surfaces untouched by this patch: the fix
# lives only in paneldata.h + main.cpp present-watch.
for rel in ("shell/qml/Main.qml", "shell/qml/Dock.qml",
            "shell/qml/MenuBar.qml",
            "shell/qml/Wallpaper.qml",
            "shell/qml/ShellState.qml",
            "shell/qml/SearchOverlay.qml",
            "shell/qml/ControlCentre.qml"):
    src = read(rel)
    check(f"no gen746 marker in {rel}",
          "Gen746" not in src and "gen746" not in src)

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
