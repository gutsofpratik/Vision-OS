#!/usr/bin/env python3
"""Calculator "=" / icon + glass animation glitch guards.

Pratik Dec 26 2026 photos: orange bottom-right key labelled
"enter" (must be "="), top-right Calculator mode icon
garbled/doubled-outline, and "in the spotlight and
everything the animation shows the glitch happens with
the glass".

Roots pinned here:
1. RPN (basic + scientific) and programmer keypads labelled
   the equals key "enter". Label is "=" in every mode; the
   RPN action stays "enter" (push) and Enter/= keys trigger.
2. calculator.svg filled the 16 box edge-to-edge, off-centre
   (ink x1..16), display separator rect crossed both outline
   walls, 4x3 r=1 dots mushed at toolbar size. Repaired in
   the MacTahoe symbolic register: inset outline, separator
   ending on the ring, 3x3 keys with gaps, viewBox present.
3. GlassBackdrop Canvas sizes were bound to animated plate
   geometry, so every morph/spring frame resized (cleared)
   the bitmaps and painted=false routed schedule() into a
   per-frame first-paint repaint with veil-only blank
   frames. Frozen front bitmap (transform-scaled to the
   animated rect) + back-canvas settle flip instead.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

calc = read("apps/glass-calculator/qml/Main.qml")
icon = read("assets/system-icons/mactahoe/calculator.svg")
backdrop = read("shell/qml/GlassBackdrop.qml")

# 1. "=" label everywhere, action/keyboard unchanged.
check("no enter key label", 'k("enter"' not in calc)
check("basic+sci RPN equals label",
      calc.count('k("=", "enter", "eq")') == 2)
check("programmer equals label", 'k("=", "eq", "eq")]' in calc)
check("hint says press =", "press enter" not in calc
      and "press =" in calc)
check("accessible equals", 'key.act === "enter" ? qsTr("Equals")'
      in calc)
check("enter key still triggers",
      'win.rpn && win.mode !== "programmer" ? "enter" : "eq"'
      in calc)
check("equals key still triggers", "Qt.Key_Equal" in calc)
check("plus-minus present", 'k("±", "neg", "digit")' in calc)
check("mode icon toolbar size", "width: 18; height: 18" in calc)

# 2. Icon geometry: inset, centred, separator on the ring.
check("icon viewBox", 'viewBox="0 0 16 16"' in icon)
check("icon no full-bleed separator",
      'width="15" height="1"' not in icon)
rect = re.search(r'<rect x="([\d.]+)" y="([\d.]+)" '
                 r'width="([\d.]+)" height="([\d.]+)"', icon)
check("icon outline inset + centred", bool(rect) and
      abs(float(rect.group(1)) * 2 + float(rect.group(3)) - 16) < 0.01
      and float(rect.group(1)) >= 2
      and float(rect.group(2)) >= 1.5)
check("icon 3x3 keys", icon.count("<circle") == 9)
check("icon placeholder white only",
      set(re.findall(r'#[0-9a-fA-F]{6}', icon)) == {"#ffffff"})

# 3. Frozen-frame backdrop: no animated-geometry Canvas
# sizes, no painted clear on geometry change, double buffer.
check("backdrop layer geometry frozen",
      "property real layerW" in backdrop
      and "root.layerW = root.width" in backdrop)
check("backdrop canvases not bound to animated size",
      "root.width + 2 * root.margin" not in backdrop
      and "root.height + 2 * root.margin" not in backdrop)
check("backdrop geometry never clears painted",
      "Math.abs(root.width - root.lastPaintW) > 1" not in backdrop)
check("backdrop double-buffered main",
      "function requestMainPaint()" in backdrop
      and "function paintMain(canvas)" in backdrop
      and "id: mainA" in backdrop and "id: mainB" in backdrop
      and "root.frontMain = canvas === mainA ? 0 : 1" in backdrop)
check("backdrop front transform-scaled",
      "xScale: root.width / Math.max(1, mainA.width)" in backdrop
      and "xScale: root.width / Math.max(1, mainB.width)" in backdrop)
check("backdrop main not anchors.fill",
      "id: mainCanvas; anchors.fill" not in backdrop)
check("backdrop settle debounce kept",
      "root.vmCheap ? 320" in backdrop
      and "root.vmCheap ? 400 : 200" in backdrop)

# 4. Blur first frame (Pratik Dec 26: "blur loads in
# delays... 8GB RAM why not using everything"): resident
# decode + bitmaps, login pre-warm stagger, no slot wait
# on open, no release on hide.
check("backdrop no release on hide",
      "else root.releaseImages()" not in backdrop)
check("backdrop probe resident",
      "source: root.effSource" in backdrop
      and "winVisible ? root.effSource" not in backdrop)
check("backdrop decode hidden prewarm",
      "if (!root.winVisible || root.effSource" not in backdrop)
check("backdrop open never waits stagger",
      "if (root.winVisible) { root.repaint(); return }"
      in backdrop)
check("backdrop repaint queues hidden",
      "function repaint() {\n        // No winVisible gate"
      in backdrop)
check("backdrop stale source resamples on open",
      "_sourceStale" in backdrop)

print(f"{n} checks, {len(fails)} failure(s)")
sys.exit(1 if fails else 0)
