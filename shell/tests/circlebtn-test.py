#!/usr/bin/env python3
"""CircleBtn batch749 F1-F10 guards (frontend batch752)."""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails=[]; n=0
def check(name,cond):
    global n; n+=1
    if not cond: fails.append(name); print("FAIL",name)
cc=(ROOT/"shell/qml/ControlCentre.qml").read_text()
m=re.search(r"component CircleBtn:.*?\n    // Labelled capsule",cc,re.S)
check("CircleBtn block found", bool(m)); b=m.group(0) if m else ""
for name,tok in [
 ("F1 live gate","readonly property bool live:"),
 ("F1 editing in gate","!win.editing"),
 ("F2 available+enabled in gate","circ.available && circ.enabled"),
 ("F2 Accessible.disabled","Accessible.disabled:"),
 ("F2 unavailable loses disc","? win.ccGlass"),
 ("F3 topmost focus ring","id: circFocusRing"),
 ("F3 focusable","Accessible.focusable: circ.live"),
 ("F3 click focuses","forceActiveFocus()"),
 ("F4 dwell suppress","dwellSuppressClick"),
 ("F4 dwell cancel on press","onPressed: mouse =>"),
 ("F5 presented prop","property bool presented: true"),
 ("F5 main caller stage gate","presented: win.stages[1] > 0.99"),
 ("F5 detail caller gate","presented: win.detailStages[3] > 0.99"),
 ("F6 CcGlass always mounted","CcGlass { anchors.fill: parent; radius: circ.radius"),
 ("F7 off disc token","win.ccOffDisc"),
 ("F8 circular hit","function insideCircle"),
 ("F8 right/middle swallowed","Qt.RightButton | Qt.MiddleButton"),
 ("F8 wheel handler","onWheel: wheel =>"),
 ("F8 cursor","Qt.PointingHandCursor"),
 ("F8 tooltip","id: circTip"),
 ("F8 pressed visual","pressedVisual"),
 ("F9 space arm","spaceArmed"),
 ("F9 auto-repeat guard","event.isAutoRepeat"),
 ("F9 modifier guard","event.modifiers"),
 ("F9 checked only checkable","Accessible.checked: circ.checkable"),
 ("F9 arrows","nextItemInFocusChain"),
 ("F10 RM fade 0","Theme.reduceMotion ? 0 : Theme.fadeMs"),
 ("F10 glyph mirror","mirror: LayoutMirroring.enabled"),
]:
    check(name, tok in (b if not name.startswith("F5 ") or "prop" in name else cc))
for tok in ("glassPill","whiteDisc","bareDisc","castShadow","CcPieceShadow { visible: circ"):
    check(f"F10 dead {tok} gone", tok not in b)
check("F6 hover does not hide CcGlass","visible: !(circArea.containsMouse" not in b)
check("F3 dead border ternary gone","border.width: circ.activeFocus ? 1 : 1" not in b)
check("F9 Stage description no state dup",'"On. Recent-apps' not in cc)
check("F9 Night Shift description consequence","Turn Night Shift" in cc)
print(f"{n-len(fails)}/{n} pass" + (f" FAILS={fails}" if fails else ""))
sys.exit(1 if fails else 0)
