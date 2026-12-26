#!/usr/bin/env python3
"""MinusBadge guards (frontend batch802, Testing batch799 F1-F8).
Edit-mode remove badge: one live gate, focus handoff +
announcement, unclipped corner, hover/press/cursor,
right/middle/wheel swallowed, post-removal pointer shield,
real focus ring + AT seams, Space arm/release."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []; n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
cc = (ROOT / "shell/qml/ControlCentre.qml").read_text()
badge = cc.split("component MinusBadge")[1].split("component CircleBtn")[0]

check("F1 live gate defined", 'readonly property bool live: win.editing' in badge
      and 'minusBadge.editKey !== ""' in badge)
check("F1 removeControl gated", "function removeControl(" in cc
      and 'if (!win.editing || key === "") return' in cc)
check("F1 no direct setShown in badge", "win.setShown" not in badge)
check("F1 focus dropped leaving edit", "onEditingChanged" in badge
      and "minusBadge.focus = false" in badge)
check("F2 focus handoff", "focusNextBadge" in cc
      and "forceActiveFocus()" in cc and "editBtn.forceActiveFocus()" in cc)
check("F2 announcement", '"Removed " + name' in cc
      and "Add Controls to restore" in cc)
check("F3 edit inset for badge corner",
      'anchors.leftMargin: win.view === "edit" ? 6 : 0' in cc
      and 'anchors.topMargin: win.view === "edit" ? 6 : 0' in cc)
check("F4 hover/pressed/cursor", "hoverEnabled: true" in badge
      and "Qt.PointingHandCursor" in badge
      and "win.ccGlassHover" in badge
      and "Theme.pressScaleIcon" in badge)
check("F5 right/middle/wheel swallowed",
      "Qt.RightButton | Qt.MiddleButton" in badge
      and "onWheel: event => { event.accepted = true }" in badge
      and "mouse.button === Qt.LeftButton" in badge)
check("F6 pointer shield", "removalShield" in cc
      and "badgeShield" in cc)
check("F7 focus ring step + AT",
      "border.width: minusBadge.activeFocus" in badge
      and "Theme.increaseContrast ? 2 : 1" in badge
      and "Accessible.ignored: true" in badge
      and "Accessible.description:" in badge
      and "from Control Centre" in badge)
check("F8 Space arm/release, no repeat",
      "spaceArmed" in badge and "isAutoRepeat" in badge
      and "Keys.onReleased" in badge
      and "activeFocusOnTab: Theme.keyboardNavigation && minusBadge.live" in badge)
print(f"{n-len(fails)}/{n} PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
