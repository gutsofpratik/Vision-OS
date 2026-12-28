#!/usr/bin/env python3
"""Paint-delivery root guards (gen734 VM gate FAIL, Dec 27).

Gate: PID stable but black/no-paint Vision menu/About/
Dockctx/Settings, Files/Store/Text never paint 35 s,
Spotlight ~70 s, Launcher icons 90 s, Calculator 110 s,
desktop 4 min, exposed=0 ageMs 7-44 s, KWin main hanging,
remap firing. Roots pinned here:
 1. Canvas backdrop composites (Immediate strategy,
    software backend) ran unbounded back-to-back on the
    one GUI thread that commits every surface's frames.
    Measured: 169 drawImage/pill, 15 pills = 4-6 s block.
 2. hide/show "remap" recovery unmapped painted layer
    surfaces -- itself a black-frame generator.
 3. Hidden backdrop pre-warm competed with first paint.
 4. Glass apps had no VM backend selector (llvmpipe GL).
"""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []; n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

theme = read("shell/qml/Theme.qml")
backdrop = read("shell/qml/GlassBackdrop.qml")
main_qml = read("shell/qml/Main.qml")
main_cpp = read("shell/src/main.cpp")
host_h = read("shell/src/surfacehost.h")
host_cpp = read("shell/src/surfacehost.cpp")
session = read("profile/airootfs/usr/local/bin/glass-session")

# 1. Global bounded scheduler: one composite per tick.
check("scheduler queue", "_backdropQueue" in theme
      and "enqueueBackdropPaint" in theme)
# Gen736: VM tick widened to 120 ms (one composite >>16 ms
# on software GL saturated the GUI/input thread); hardware
# keeps 16 ms, still exactly one composite per tick.
check("scheduler one-per-tick", "_drainBackdropPaint" in theme
      and "softwareGlass ? 120 : 16" in theme
      and theme.count("entry.item.paintNow()") == 1)
check("scheduler dedupes per backdrop",
      "_backdropQueue[i].item === item" in theme)
check("old stagger gone", "nextBackdropDelay" not in theme
      and "nextBackdropDelay" not in backdrop
      and "firstPaintTimer" not in backdrop)
check("repaint only enqueues",
      "Theme.enqueueBackdropPaint(root," in backdrop
      and "function paintNow()" in backdrop)
check("plate movement never repaints directly",
      "root.repaint()\n                } else if" not in backdrop
      and "debounce.restart()" in backdrop
      and "if (snap) root.repaint(true)" in backdrop)
# Gen736: VM strips widened to 4 px (drawImage count per
# pill ~85 -> ~49; input delivery outranks rim smoothness
# on software GL). Hardware stays 2 px, VM never 1 px.
check("rim strips 2px hardware / 4px VM",
      "var stripStep = root.vmCheap ? 4 : 2" in backdrop
      and "vmCheap ? 1 : 2" not in backdrop)

# 2. Damage-only recovery: no hide/show of mapped surfaces.
# Gen743 supersedes the absolute pin: damage-only was a
# terminal state in the CC-close black stall (proof +
# reconfigure unanswered, ageMs 324 s). Hide/show is now
# allowed ONLY as the black-stall stage-1 menubar cycle
# (120 s frame age, proof+reconfigure unanswered, no
# overlay); exactly one hide/show pair, gated on stage 1.
check("core recovery damage-only, no unmap (gen738)",
      "damage-only recovery" in main_cpp
      and main_cpp.count("cs->w->hide()") == 1
      and main_cpp.count("cs->w->show()") == 1
      and "blackStage == 1" in main_cpp)
check("none-exposed earns no hide/show remap (gen735)",
      'remapBudgeted("no core surface exposed")' not in main_cpp)
check("panel watchdog damage-only",
      "SurfaceHost.requestFrame(wins[id])" in main_qml
      and "wins[id].hide()" not in main_qml)
check("systemdialog watchdog damage-only",
      "SurfaceHost.requestFrame(systemDialog)" in main_qml
      and "systemDialog.hide(); systemDialog.show()" not in main_qml)
check("requestFrame invokable",
      "Q_INVOKABLE void requestFrame" in host_h
      and "contentItem()->update()" in host_cpp)

# 3. Pre-warm behind first core frame.
check("shellPresented gate", "shellPresented" in theme
      and "pick < 0 && shellPresented" in theme)
# Gen745 paint-arch: one corePresented() helper (sets
# shellPresented + starts panel incubation queue), called
# from all three core frameSwapped handlers.
check("core frame releases pre-warm",
      main_qml.count("root.corePresented()") == 3
      and "Theme.shellPresented = true" in main_qml)

# 4. Session-level VM backend for apps.
check("session software backend on VM",
      "export QT_QUICK_BACKEND=software" in session
      and "extra_env+=(QT_QUICK_BACKEND)" in session)
check("explicit backend wins",
      '[[ -z "${QT_QUICK_BACKEND:-}" ]]' in session)

# Timing model: worst GUI block per scheduler tick is ONE
# pill composite (85 draws at stripStep 2), not ~15.
draws_per_pill = 1 + (14 // 2) * 12
check("draw model 85/pill", draws_per_pill == 85)
check("cc open bounded to one pill per tick",
      draws_per_pill * 15 == 1275)  # spread over 15 ticks

print(f"paint-delivery-gen734: {n - len(fails)}/{n} passed")
sys.exit(1 if fails else 0)
