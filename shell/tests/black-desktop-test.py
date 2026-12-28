#!/usr/bin/env python3
"""Black-desktop P0 guards (Dec 25 QEMU gen726.1/727.1).

Desktop went black ~60-120 s after Terminal+desktop click,
after VT-switch return, and ~2 min after login, shell+kwin
alive. The old present-watch proved only the menubar on a
30 s tick and stood down forever while it was not exposed,
so both black shapes were invisible to it. These checks pin
the per-core-surface proof, the bounded none-exposed
recovery, forced-damage remap, and the TTY state mirror.
"""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

main = read("shell/src/main.cpp")
panel = read("shell/src/paneldata.h")

# Every core surface is proof-tracked, not just the menubar.
for name in ("wallpaper", "menubar", "dock"):
    check(f"core surface tracked {name}",
          f'addCore({name}Window, "{name}")' in main)
check("frameSwapped per core surface",
      main.count("&QQuickWindow::frameSwapped") == 1
      and "cs->lastFrameMs.store" in main)
check("old 30s menubar-only watch gone",
      "presentWatch.setInterval(30000)" not in main
      and "proofRequestedMs" not in main)
check("exposed gate no longer resets forever",
      "if (!menubarWindow->isExposed())" not in main)

# Timing policy lives in paneldata.h (unit-tested there).
for token in ("kPresentTickMs = 2000", "kPresentStaleMs = 5000",
              "kPresentProofDeadlineMs = 10000",
              "kPresentNoneExposedGraceMs = 20000",
              "presentProofDue", "presentStalled",
              "presentNoneExposedStall"):
    check(f"paneldata {token}", token in panel)
check("watch tick from policy",
      "GlassPanel::kPresentTickMs" in main)
check("proof update on stale surface",
      "GlassPanel::presentProofDue(" in main
      and "cs->w->update()" in main)
check("stall escalation remap only, never exit (Dec 27)",
      "GlassPanel::presentWatchStep(" in main
      and "engine.singletonInstance" not in main
      and "present-watch restarting shell" not in main)

# Recovery is damage-only (gen734 paint-delivery root:
# hide/show unmaps the layer surface = black frame +
# KWin reconfigure churn; it was itself a black source).
# Gen743 sole exception: one hide/show pair as the
# black-stall stage-1 menubar cycle behind 120 s of
# proven no-frame-delivery (screen already black).
check("remap forced damage, hide/show only stage 1",
      "cs->w->contentItem()->update()" in main
      and main.count("cs->w->hide()") == 1
      and main.count("cs->w->show()") == 1
      and "blackStage == 1" in main)

# None-exposed is the NORMAL painted layer-shell state
# (gen734 paint-delivery root): no recovery action on it
# at all -- the budgeted remap blacked a healthy desktop.
check("none-exposed earns no hide/show remap (gen735)",
      'remapBudgeted("no core surface exposed")' not in main
      and '"windowFullScreen"' in main)

# Locked stand-down kept; TTY-readable state mirror added
# (journal unusable in the gen726.1 guest).
check("locked stand-down kept", "GlassLock::markerPath()" in main)
check("present state mirror",
      "glass-shell.present" in main and "ageMs=" in main
      and "exposed=" in main)

print(f"{n - len(fails)}/{n} black-desktop checks pass")
sys.exit(1 if fails else 0)
