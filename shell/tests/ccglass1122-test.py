#!/usr/bin/env python3
"""CcGlass whole-surface guards (Testing batch1119 F1-F10,
frontend batch1122). Static audit pins: hover veil reaches
the glass, CircleBtn hover keeps blur/refraction, Increase
Contrast flattens like Reduce Transparency, Light rim/bottom
shade exist, empty-slot dim spares the backdrop, specular
sits inside the focus ring, narrow geometry is clamped,
appearance flips cross-fade, backdrop recheck is not 100 ms
+ debounce, overlapping glass composites the pill beneath.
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

cc = read("shell/qml/ControlCentre.qml")
bd = read("shell/qml/GlassBackdrop.qml")

# CcGlass component body only.
m = re.search(r"component CcGlass: Item \{(.*?)\n    \}\n", cc, re.S)
check("CcGlass component found", m is not None)
g = re.sub(r"\s+", " ", m.group(1)) if m else ""

# F1: hover steps the veil inside CcGlass; default-veil
# hosts pass their hover state in.
check("F1 CcGlass hovered property",
      "property bool hovered" in g)
check("F1 effVeil steps to ccGlassHover",
      "ccg.hovered ? win.ccGlassHover" in g)
for site in ("hovered: tileArea.containsMouse",
             "hovered: drowArea.containsMouse",
             "hovered: slotHover.hovered",
             "hovered: addHover.hovered",
             "hovered: backHover.hovered"):
    check("F1 host passes " + site, site in cc)

# F2: CircleBtn hover no longer hides CcGlass.
check("F2 no hover visible:false on CircleBtn glass",
      "!(circArea.containsMouse" not in cc)
check("F2 CircleBtn veil still host colour",
      "veil: circ.color" in cc)

# F3: solid gate is RT||IC (win.ccSolid) for backdrop,
# veil and sheen; bare reduceTransparency gate is gone
# from CcGlass.
check("F3 backdrop gated on ccSolid",
      "ccg.backdrop && !win.ccSolid" in g)
check("F3 sheen gated on ccSolid", "win.ccSolid ? 0" in g
      or "!win.ccSolid" in g)
check("F3 no bare reduceTransparency in CcGlass",
      "Theme.reduceTransparency" not in g)
check("F3 backdrop paint key carries increaseContrast",
      "Theme.increaseContrast" in bd)

# F4: Dec 26 removed painted sheen/arc as fake rim, so
# Light bottom definition is the host hairline border --
# revealed by insetting the finish inside it, never by
# repainting a shade. No sheen/arc returns.
check("F4 no painted sheen/arc returns",
      "Gradient" not in g)
check("F4 finish inset reveals hairline",
      "anchors.margins: 1" in g)

# F5: empty slot dims veil/sheen via dim, backdrop opaque;
# whole-CcGlass opacity dim is gone.
check("F5 CcGlass dim property", "property real dim" in g)
check("F5 empty slot dim 0.55", "dim: 0.55" in cc)
check("F5 no whole-glass opacity dim",
      "radius: 39; opacity: 0.55" not in cc)
check("F5 backdrop not dimmed",
      "opacity: ccg.dim" not in g.split("GlassBackdrop")[1]
      .split("}")[0] if "GlassBackdrop" in g else False)

# F6: glass inset inside the host border so the focus ring
# reads continuous; arc inside the ring.
check("F6 backdrop inset 1px",
      "anchors.margins: 1" in g)
check("F6 veil inset inside ring",
      g.count("anchors.margins: 1") >= 2)

# F7: radius clamped to half size, arc x inside the curve,
# gradient/arc widths clamped non-negative, strength clamped.
check("F7 radius clamped",
      "Math.min(ccg.radius, width / 2, height / 2)" in g)
check("F7 inset radius clamped",
      "Math.max(0, ccg.r - 1)" in g)
check("F7 strength clamped", "effStrength" in g)

# F8: veil + sheen cross-fade on appearance/tint/RT flips.
check("F8 veil colour Behavior",
      g.count("Behavior on color") >= 1)
check("F8 host colour fades present",
      cc.count("Behavior on color") >= 10)

# F9: plate recheck faster than 100 ms, movement repaints
# directly (cap-gated), jump test uses effective plate pos.
check("F9 plate timer 33ms", "? 1000 : 33" in bd)
check("F9 no 100ms plate timer", ": 100;" not in bd)
# gen734 paint-delivery root: movement must NOT repaint
# directly (entrance-spring storm blocked frame commit);
# settle debounce + snap-urgent enqueue instead.
check("F9 movement schedules, never direct repaint",
      "if (snap) root.repaint(true)" in bd.split("plateTimer")[1]
      .split("rearmPlateTimer")[0]
      and "debounce.restart()" in bd.split("plateTimer")[1]
      .split("rearmPlateTimer")[0])
check("F9 jump uses effPlate", "root.effPlateX" in bd
      .split("function scheduleJump")[1].split("}")[0])

# F10: overlapping glass composites pill veil beneath and
# blurs firmer; badge + tile disc opt in.
check("F10 overGlass property", "property bool overGlass" in g)
check("F10 double-veil alpha",
      "(1 - ccg.veil.a) * (1 - win.ccGlass.a)" in g
      or "(1 - base.a) * (1 - win.ccGlass.a)" in g)
check("F10 badge+disc opt in", cc.count("overGlass: true") >= 2)

print(f"\n{n - len(fails)}/{n} checks pass"
      if not fails else f"\n{len(fails)} failure(s) of {n}")
sys.exit(1 if fails else 0)
