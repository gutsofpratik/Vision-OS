#!/usr/bin/env python3
"""Expose/cursor repaint root guards (gen738 VM gate FAIL).

Gate: greeter fixed, desktop cursor frames 4/5 byte-identical,
CC never paints and retry blacks desktop, ageMs to 386 s with
exposed=0, apps black/stale, no sidebar seen. Roots pinned:
 1. Canvas backdrop composites cannot be scheduler-bounded:
    paintNow() only requestPaint()s; onPaint executes in the
    window render sync and every hidden-panel Canvas paints
    in the first visible sync before first frameSwapped
    (offscreen software-backend proof in REPORT). CC first
    frame waited on ~15 composites on the GUI thread.
    Fix: Lane H stand-down restored -- canvas off on
    software/VM, veil material; hardware unchanged.
 2. Layer-configure recovery on mapped surfaces blacked the
    desktop (reconfigs, no paint ever answered). Damage-only.
 3. Window-geometry springs resize layer surfaces per frame
    on software/VM. Snap geometry, animate content only.
"""
import pathlib, re
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []; n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

bd = read("shell/qml/GlassBackdrop.qml")
cc = read("shell/qml/ControlCentre.qml")
search = read("shell/qml/SearchOverlay.qml")
acc = read("shell/qml/AccessibilityPanel.qml")
main_cpp = read("shell/src/main.cpp")
host_cpp = read("shell/src/surfacehost.cpp")
panel = read("shell/qml/GlassPanel.qml")

# 1. VM canvas stand-down, veil remains, hardware recipe kept.
check("canvas off on VM", "property bool canvasEnabled: !root.vmCheap" in bd)
check("canvas not unconditional", "canvasEnabled: true" not in bd)
check("probe decode gated", 'source: root.canvasEnabled ? root.effSource : ""' in bd)
check("loadImages gated", "if (!root.canvasEnabled" in bd)
check("ready gated on canvasEnabled", "readonly property bool ready: root.canvasEnabled" in bd)
# Gen747: plate timer also tracks on VM (mapToItem only,
# settle-commits the off-thread provider plate; no Canvas
# repaint -- movement branch is vmCheap-gated to vmSettle).
check("plate timer gated", "running: (root.canvasEnabled || root.vmCheap)" in bd
      and "if (root.vmCheap) vmSettle.restart()" in bd)
check("hardware recipe kept", "function paintMain(canvas)" in bd
      and "rim refraction" in bd.lower())
check("veil material remains", "Rectangle { id: body" in panel
      and "color: root.material ? root.color" in panel)
check("cc veil remains", "color: ccg.effVeil" in cc)

# 2. Damage-only recovery, no configure on mapped surfaces.
check("reconfigureFrame damage-only",
      "damage-only" in host_cpp
      and host_cpp.count("configureWindow(w);") == 1)  # configure() only
check("present-watch damage-only",
      "damage-only recovery" in main_cpp
      and "damage+reconfigure" not in main_cpp)
# Gen743: exactly one hide/show pair, only as the
# black-stall stage-1 menubar cycle (120 s frame age,
# proof+reconfigure unanswered, no overlay).
check("hide/show only at black-stall stage 1 (gen743)",
      main_cpp.count("cs->w->hide()") == 1
      and main_cpp.count("cs->w->show()") == 1
      and "blackStage == 1" in main_cpp)

# 3. Window-geometry springs off on software/VM.
check("cc geometry snap on VM",
      cc.count("!Theme.softwareGlass") >= 2)
check("search height snap on VM",
      "enabled: !win.motionOff && !Theme.softwareGlass" in search)
check("accessibility height snap on VM",
      "!Theme.softwareGlass" in acc)

# pkgrel bumped with the shell change.
_pr = re.search(r"^pkgrel=(\d+)", read("packaging/glass-shell/PKGBUILD"), re.M)
_prs = re.search(r"pkgrel = (\d+)", read("packaging/glass-shell/.SRCINFO"))
check("pkgrel >=302 (302 gen740 kwin-composite)", bool(_pr and _prs)
      and int(_pr.group(1)) >= 302 and _pr.group(1) == _prs.group(1))

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
