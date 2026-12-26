#!/usr/bin/env python3
# Chip batch789 F1-F8 static grammar checks (batch792).
# Static harness only -- NOT VM proof.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-translate/qml/Main.qml").read_text()
start = qml.index("component Chip:")
end = qml.index("component SectionLabel:", start)
chip = qml[start:end]
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

# F1 ancestor-live gating + focus release
check("F1 ancestor walk", "_ancestorLive" in chip and "while (p)" in chip)
check("F1 live gates tab/keys/mouse/AT", chip.count("_live") >= 6)
check("F1 focus released on hide/disable", "_releaseIfDead" in chip and "focus = false" in chip)
check("F1 activate rechecks live synchronously", "function activate(fromMouse)" in chip and "if (!chip._liveNow())" in chip)
# F2 press grammar
check("F2 space arm/release", "_spaceHeld" in chip and "Keys.onReleased" in chip)
check("F2 auto-repeat guard", "isAutoRepeat" in chip)
check("F2 Esc cancels held space", "Qt.Key_Escape" in chip)
# F3 mouse focus / reveal
check("F3 noteMouseFocus before force", "Theme.noteMouseFocus()" in chip)
check("F3 ring keyboard only", "Theme.keyboardNavigation" in chip)
check("F3 reveal keyboard arrival only", "noteFocusArrival" in chip and "_reveal" in chip)
# F4 disabled/empty AT honesty
check("F4 disabled info is StaticText", "Accessible.StaticText" in chip)
check("F4 empty label inert", "_hasLabel" in chip)
check("F4 inner text ignored", "Accessible.ignored: true" in chip)
# F5 roving groups
check("F5 arrows/Home/End roving", all(k in chip for k in
      ("Qt.Key_Left","Qt.Key_Right","Qt.Key_Up","Qt.Key_Down","Qt.Key_Home","Qt.Key_End")))
check("F5 type-ahead", "_typeAhead" in chip)
check("F5 one tab stop per group", "_tabStop" in chip)
# F6 pointer ladder
check("F6 hover not selection", "Theme.selection" not in chip and "Theme.capsuleHover" in chip)
check("F6 pressed step + drag-off", "_pressed" in chip and "containsMouse" in chip and "sidebarSelectionHover" in chip)
check("F6 right/middle swallowed", "Qt.RightButton" in chip and "Qt.MiddleButton" in chip)
check("F6 double-click guard", "_lastTapMs" in chip)
check("F6 no wheel handler (scroll passes)", "onWheel" not in chip)
# F7 tooltip + copied feedback
check("F7 truncated tooltip", "GlassTooltip" in chip and "truncated" in chip)
check("F7 copied feedback", "copyChip" in chip and "_copied" in chip)
check("F7 copy call sites opt in", qml.count("copyChip: true") >= 3)
# F8 RTL + focus ring tokens
check("F8 LayoutMirroring RTL", "LayoutMirroring.enabled" in chip)
check("F8 elide mirrored", "ElideLeft" in chip)
check("F8 focus ring tokens, no dead ternary", "Theme.focusRingWidth" in chip and "? 1 : 1" not in chip)
check("F8 arrow mirrored at call sites", qml.count("win.chipArrow()") >= 2)
print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
