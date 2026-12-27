#!/usr/bin/env python3
"""gen734 CC/Dock/Spotlight/blur guards (Pratik Dec 27, 2026).

Pins: CC has no whole-dialog slab (material:false is live code,
not commented out), full tile set on first frame (no cascade
hiding rows, open lands on main), Dock mouse press never leaves
a keyboard selection ring, Spotlight capsule refraction is
rim-only, and backdrop movement does not repaint-storm during
entrance springs (blur first frame, frozen bitmap rides).
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()
def code(p): return re.sub(r"//.*", "", read(p))

cc = code("shell/qml/ControlCentre.qml")
dock = code("shell/qml/Dock.qml")
bd = code("shell/qml/GlassBackdrop.qml")
search = code("shell/qml/SearchOverlay.qml")
field = code("shell/qml/TextFieldLike.qml")
theme = code("shell/qml/Theme.qml")

# CC slab: material:false live, no commented-out props line.
check("cc panel material false live", "material: false" in cc)
check("cc no comment-swallowed props",
      not re.search(r"//[^\n]*;\s*(color|material|visible):", read("shell/qml/ControlCentre.qml")))
# Full CC first frame.
check("cc open lands main", 'win.view = "main"' in cc and "pendingCcView" in cc)
check("cc no cascade restart on open", "cascadeAnim.restart()" not in cc)
check("cc cascade forced 1", "win.cascade = 1" in cc)
# Dock selection: only keyboard sets kbIndex.
check("dock press does not set kbIndex",
      "win.kbIndex = cell.index" not in dock
      and "win.kbIndex = win.entries.length" not in dock)
check("dock clearHover clears kbIndex",
      re.search(r"function clearHover\(\) \{\s*win\.kbIndex = -1", dock) is not None)
check("dock kbMove still sets kbIndex", "win.kbIndex = Math.max" in dock)
# Blur late: movement debounces, snap enqueues urgent, no VM
# over-shift. Root-4 plate/strip hunks superseded by
# paint-delivery (global bounded scheduler): repaint() only
# enqueues, so assertions pin the merged mechanism.
check("backdrop movement debounce", "debounce.restart()" in bd
      and "if (snap) root.repaint(true)" in bd)
check("backdrop snap repaint", "root.repaint(true)" in bd
      and "enqueueBackdropPaint" in bd)
check("backdrop no vm rim multiplier", "vmCheap ? 1.25" not in bd)
check("backdrop no vm exponent cap", "Math.min(root.rimExponent, 1.4)" not in bd)
# Gen736 mouse-input supersedes: VM rim strips 4px (hardware 2px)
# to cut per-pill drawImage ~85->49 on software GL (cursor-freeze P0).
check("backdrop strip step vm4/hw2", "var stripStep = root.vmCheap ? 4 : 2" in bd)
check("backdrop visible urgent via scheduler",
      "urgent === true || root.winVisible" in bd)
check("theme prewarm gated on first frame",
      "shellPresented" in theme and "_backdropQueue" in theme)
# Spotlight rim-only refraction.
check("search field bezel 10 shift 11",
      "backdropBezel: 10" in search and "backdropRimShift: 11" in search)
check("search chip bezel 10", search.count("bezel: 10; rimShift: 11") >= 1)
check("search expanded bezel 14 shift 13", "bezel: 14; rimShift: 13" in search)
check("field passes bezel/shift", "bezel: root.backdropBezel" in field
      and "rimShift: root.backdropRimShift" in field)
# No fake border / blue sweep reintroduced in these surfaces.
for name, src in (("cc", cc), ("search", search), ("backdrop", bd)):
    check(f"{name} no specular arc canvas", "specular" not in src.lower())

print(f"{n - len(fails)}/{n} checks passed")
sys.exit(1 if fails else 0)
