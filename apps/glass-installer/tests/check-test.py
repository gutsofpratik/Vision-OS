#!/usr/bin/env python3
"""Installer Check (license-agree checkbox) guards — frontend batch807,
Testing batch804 F1-F8. Static grammar pins; VM click proof still owed."""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
src = (ROOT / "apps/glass-installer/qml/Main.qml").read_text()
m = re.search(r"component Check: Item \{(.*?)\n    \}\n", src, re.S)
check("Check component found", m is not None)
c = m.group(1) if m else ""
# F1 keyboard/AT gate
for t in ("activeFocusOnTab: checkRoot.enabled", "Keys.onSpacePressed",
          "Keys.onReturnPressed", "Keys.onEnterPressed", "isAutoRepeat",
          "Accessible.role: Accessible.CheckBox", "Accessible.name:",
          "Accessible.checked: checkRoot.checked",
          "Accessible.onPressAction", "Theme.focusRing",
          "checkRoot.activeFocus"):
    check(f"F1 {t}", t in c)
# F2 IC load + accentInk
check("F2 increaseContrast loaded", "Theme.increaseContrast = Prefs.increaseContrast" in src)
check("F2 glyph accentInk", "Theme.accentInk" in c and 'color: "white"' not in c)
# F3 long/RTL/empty/markup
for t in ("wrapMode: Text.WordWrap", "textFormat: Text.PlainText",
          "LayoutMirroring.enabled", "win.contentW", "qsTr(\"Checkbox\")"):
    check(f"F3 {t}", t in c)
# F4 press/drag/double/wheel/right-middle
for t in ("acceptedButtons: Qt.LeftButton", "onWheel", "wheel.accepted = false",
          "pressedArmed", "lastToggleMs", "Qt.darker(Theme.accent"):
    check(f"F4 {t}", t in c)
# F5 cursor/hover/hit height
check("F5 arrow cursor", "cursorShape: Qt.ArrowCursor" in c
      and "PointingHandCursor" not in c)
check("F5 hit height >=32", "Math.max(32" in c)
check("F5 row hover", "checkArea.containsMouse" in c and "Theme.hover" in c)
# F6 RM gates all behaviors
for t in ("Theme.reduceMotion ? 0 : Theme.springMs",
          "Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.fadeMs",
          "Theme.reduceMotion ? 0 : Theme.hoverMs"):
    check(f"F6 {t}", t in c)
# F7 enabled + required hint
for t in ("property bool enabled: true", "Theme.disabledFill",
          "Theme.disabledText", "requiredHint", "enabled: checkRoot.enabled"):
    check(f"F7 {t}", t in c)
check("F7 call site hint", "requiredHint:" in src)
# F8 flat tokens, no glassAlpha capsule, RT/IC border
check("F8 no capsule fill", "Theme.capsule" not in c)
for t in ("flatFill", "Theme.reduceTransparency || Theme.increaseContrast",
          "Qt.darker(Theme.accent, 1.2)"):
    check(f"F8 {t}", t in c)
print(f"{n-len(fails)}/{n} PASS" if not fails else f"{len(fails)} FAIL of {n}")
sys.exit(1 if fails else 0)
