#!/usr/bin/env python3
"""CC Esc + Dock hover-clean guards (restart Dec 30, 2026).

Working parts stay untouched (gen744 CC arrow / Dock hover
PASS): arrow expands without toggling, Dock hover is
magnification + tooltip only (no selection ring/glow/sweep),
no fake border/reflection (GlassEdge/GlassPanel/CcGlass paint
no sheen/specular), CC pieces float (no whole-dialog slab),
full tile set first frame. Broken gaps fixed here: Esc must
reach the window Escape shortcut from every CC focus holder
(CircleBtn accepted it unconditionally; Add-view search Esc
signal was unconnected), so Esc backs out / closes.
"""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []; n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()
def code(p): return re.sub(r"//.*", "", read(p))

cc = code("shell/qml/ControlCentre.qml")
dock = code("shell/qml/Dock.qml")
edge = code("shell/qml/GlassEdge.qml")
panel = code("shell/qml/GlassPanel.qml")
slider = code("shell/qml/SliderLike.qml")
pill = code("shell/qml/PillButton.qml")
field = code("shell/qml/TextFieldLike.qml")

# --- Esc contract: shortcut steps detail->main, edit->main,
# add->edit, main->close; slider drag cancels first.
check("esc shortcut exists", 'Shortcut { sequence: "Escape"; enabled: win.open' in cc)
check("esc add->edit", 'win.view === "add") win.view = "edit"' in cc)
check("esc detail->back", 'win.view !== "edit") win.goBack()' in cc)
check("esc edit->main", 'win.view === "edit") win.view = "main"' in cc)
check("esc main->close", "ShellState.closeTopmost()" in cc)
check("esc slider drag first", "brightSlider.cancelDrag()" in cc
      and "volSlider.cancelDrag()" in cc)
# No CC focus holder swallows Esc unconditionally.
m = re.search(r"component CircleBtn:.*?component Capsule:", cc, re.S)
circ = m.group(0) if m else ""
check("circle esc only when armed", "event.accepted = wasArmed" in circ)
check("circle esc not unconditional",
      not re.search(r"Key_Escape\) \{[^}]*event\.accepted = true", circ))
check("capsule esc passes", "tile.spaceArmed = false; event.accepted = false" in cc)
check("badge esc conditional", "else event.accepted = false" in cc)
check("slider esc only pressed", "if (area.pressed)" in slider)
check("pill esc only armed", "if (root.spaceArmed)" in pill)
check("field esc clears or emits", "root.escapePressed()" in field)
check("picker esc connected", 'onEscapePressed: win.view = "edit"' in cc)
check("focus detail=backBtn", "win.focusItem(backBtn)" in cc)
check("focus add=pickerSearch", "win.focusItem(pickerSearch)" in cc)

# --- CC surface/arrow (working, pinned unchanged).
check("cc no slab material false", "material: false" in cc)
check("cc transparent window", 'color: "transparent"' in cc)
check("cc open lands main", 'win.view = "main"' in cc)
check("cc cascade forced 1", "win.cascade = 1" in cc)
check("cc no cascade restart", "cascadeAnim.restart()" not in cc)
check("arrow expands signal", "signal expanded()" in cc and "tile.expanded()" in cc)
check("arrow strip above tile", "width: 36" in cc)
check("right-click alias expand", "Qt.RightButton) tile.expand()" in cc)
check("toggle gates on available", "if (!tile.live || !tile.available) return" in cc)
check("expand not gated on available",
      "if (!tile.live || !tile.expandable) return" in cc)
check("double-action guard", "capsuleActionAllowed" in cc)

# --- Fake border/reflection stays removed; real backdrop kept.
check("glassedge noop", "Canvas" not in edge and "Rectangle" not in edge)
for name, src in (("cc", cc), ("dock", dock), ("panel", panel)):
    check(f"{name} no specular", "specular" not in src.lower())
    check(f"{name} no sheen paint", "sheen" not in src.lower())
check("cc backdrop kept", "GlassBackdrop" in cc and "rimShift: Theme.ccRimShift" in cc)
check("dock backdrop kept", "backdropRimShift: Theme.dockRimShift" in dock)
check("dock plate shadowless", "clearPlate: true; shadow: false" in dock)
check("cc piece shadow empty", "component CcPieceShadow: Item" in cc)

# --- Dock hover = magnification + tooltip only.
check("dock scaleFor hover", "scale: win.scaleFor(cell.centre)" in dock)
check("dock shiftFor neighbours", "win.shiftFor(cell.centre)" in dock)
check("dock press no kbIndex", "win.kbIndex = cell.index" not in dock)
check("dock clearHover clears kb", re.search(
    r"function clearHover\(\) \{\s*win\.kbIndex = -1", dock) is not None)
check("dock ring kb only", "visible: win.kbIndex === cell.index" in dock)
check("dock no hover glow token", "glow" not in dock.lower())
check("dock no blue sweep", "sweep" not in dock.lower().replace(
    "sweep switches", "").replace("10fps sweep", ""))
check("dock tooltip on hover", "win.hoverLabel = cell.modelData.name" in dock)
check("dock plate hover clears", "win.clearHover()" in dock)
check("dock magnify pref gate", "if (!win.magnify || Theme.reduceMotion || win.pointerX < 0) return -9999" in dock)

print(f"{n - len(fails)}/{n} checks passed")
sys.exit(1 if fails else 0)
