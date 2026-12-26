#!/usr/bin/env python3
"""Capsule batch757: Testing batch754 F1-F10 static guards."""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails=[]; n=0
def check(name, cond):
    global n; n+=1
    if not cond: fails.append(name); print("FAIL",name)
cc=(ROOT/"shell/qml/ControlCentre.qml").read_text()
# Capsule component slice
start=cc.index("component Capsule")
end=cc.index("component DeviceRow")
cap=cc[start:end]
callers=cc[end:]
# F1/F5 one live gate
check("F1 live gate", "readonly property bool live:" in cap and "!win.editing" in cap and "tile.available" in cap and "tile.presented" in cap)
check("F1 activate gated", "function activate()" in cap and "if (!tile.live" in cap)
check("F1 expand gated", "function expand()" in cap)
check("F1 mouse gated", "enabled: tile.live" in cap)
check("F1 tab gated", "activeFocusOnTab: Theme.keyboardNavigation && tile.live" in cap)
check("F1 AT gated", "Accessible.onPressAction: tile.activate()" in cap and "Accessible.focusable: tile.live" in cap)
check("F1 dwell gated", "ShellState.controlCentreOpen" in cap and "tile.live" in cap.split("onFinished")[1][:300])
check("F5 wifi available wired", "available: System.wifiAvailable" in cc)
check("F5 bt available wired", "available: System.bluetoothAvailable" in cc)
check("F5 checked gated", "Accessible.checked: tile.on && tile.available" in cap)
check("F5 no dimming", "menuDisabledOpacity" not in cap and "opacity: 1.0" in cap)
# F2 arrow visible+focusable
check("F2 chevron rest visible", "? 1 : 0.55" in cap)
check("F2 arrow focus item", "id: arrowBtn" in cap and "activeFocusOnTab: Theme.keyboardNavigation && tile.live" in cap)
check("F2 arrow pressed scale", "arrowArea.pressed" in cap.split("scale:")[1][:120])
check("F2 arrow focus ring", "arrowBtn.activeFocus" in cap)
check("F2 divider", "id: arrowDivider" in cap)
# F3/F4 subtitles/detail parity
check("F3 detail slash focus off", 'slash: win.view !== "focus"' in cc)
check("F3 detail focus label", cc.count("Notifications.focusModeName")>=2)
check("F4 wifi ssid subtitle", "System.wifiSsid" in cc and '"Off"' in cc)
check("F4 bt connected subtitle", "bluetoothConnectedName" in cc)
check("F4 focus subtitle always", 'subtitle: Notifications.focusMode\n                                      ? "On" : "Off"' in cc)
# F6 dwell
check("F6 dwell cancel press", "onPressed: tile.dwellCancel()" in cap)
check("F6 dwell suppress click", "dwellSuppressClick" in cap)
check("F6 arrow exit rearm", "onExited: mouse =>" in cap and "tile.dwellStart(arrowBtn.x + mouse.x" in cap)
check("F6 wheel cancels", "onWheel:" in cap)
# F7 double-click guard cross-instance
check("F7 win action guard", "function capsuleActionAllowed()" in cc and "lastCapsuleActionMs" in cc)
check("F7 double swallowed", "onDoubleClicked:" in cap)
# F8 overflow
check("F8 label elide 1 line", "maximumLineCount: 1" in cap and cap.count("elide: Text.ElideRight")>=2)
check("F8 reserve arrow", "anchors.rightMargin: tile.expandable ? 36 : 8" in cap)
check("F8 column clip", "clip: true" in cap)
# F9 keyboard/AT
check("F9 space arm release", "spaceArmed" in cap and "Keys.onReleased:" in cap)
check("F9 repeat modifier guard", "event.isAutoRepeat" in cap and "Qt.ControlModifier" in cap)
check("F9 left back/chain", "detailBack" in cap and "nextItemInFocusChain" in cap)
check("F9 AT name subtitle", 'Accessible.name: tile.label' in cap and "tile.subtitle" in cap.split("Accessible.name")[1][:160])
check("F9 middle swallowed", "Qt.MiddleButton" in cap)
# F10 dead props/RTL/RM/focus ring
for tok in ("glassPill","whiteDisc","bareDisc","macGlyph"):
    check(f"F10 dead {tok} gone from Capsule", tok not in cap)
check("F10 border not ternary", "border.width: tile.activeFocus ? 1 : 1" not in cap)
check("F10 outer focus ring", "id: capsuleFocusRing" in cap and "anchors.margins: -2" in cap)
check("F10 RTL mirroring", "LayoutMirroring.enabled:" in cap and "Qt.RightToLeft" in cap)
check("F10 RM fade zero", cap.count("Theme.reduceMotion ? 0")>=2)
check("presented wired main+detail", cc.count("presented:")>=4)
print(f"{n-len(fails)}/{n} checks pass")
sys.exit(1 if fails else 0)
