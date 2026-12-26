#!/usr/bin/env python3
"""NcWidgetCard guards (frontend batch867, Testing batch864 F1-F10)."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails=[]; n=0
def check(name, cond):
    global n; n+=1
    if not cond: fails.append(name); print("FAIL", name)
nc=(ROOT/"shell/qml/NotificationCentre.qml").read_text()
card=nc[nc.index("component NcWidgetCard"):nc.index("// Click-away")]
# F1 keyboard
check("F1 tab stop interactive", "activeFocusOnTab: card.interactive" in card)
check("F1 space", "Keys.onSpacePressed" in card)
check("F1 return+enter", "Keys.onReturnPressed" in card and "Keys.onEnterPressed" in card)
check("F1 focus ring", "Theme.focusRing" in card and "activeFocus" in card)
check("F1 arrows no scroll focused", "ncCalCard.activeFocus" in nc and "ncWeatherCard.activeFocus" in nc)
# F2 AT
check("F2 focusable", "Accessible.focusable: card.interactive" in card)
check("F2 calendar date in name", "Calendar, %1 %2" in nc)
check("F2 weather empty fallback", 'win.weather.name' in nc and 'qsTr("Weather, %1. Open Weather")' in nc)
check("F2 clock name", 'qsTr("Clock, %1")' in nc)
# F3 hover/press/cursor
check("F3 hover", "hoverEnabled: card.interactive" in card and "Theme.cardHover" in card)
check("F3 cursor", "Qt.PointingHandCursor" in card)
check("F3 pressed paint", "containsMouse" in card and "pressed" in card)
# F4 consume/wheel
check("F4 all buttons", "acceptedButtons: Qt.AllButtons" in card)
check("F4 mouse always enabled", "enabled: card.interactive" not in card)
check("F4 wheel forwards", "onWheel" in card and "wheelScrolled" in nc and "win.scrollBy" in nc)
check("F4 left only activates", "mouse.button === Qt.LeftButton" in card)
# F5 single-fire/drag-off
check("F5 guard", "_fired" in card and "function fire()" in card)
check("F5 reset timer", "fireReset" in card)
# F6 long/empty/narrow
check("F6 value elide+width", card.count("elide: Text.ElideRight")>=2 and "width: parent.width" in card)
check("F6 empty ignored", "Accessible.ignored:" in card)
check("F6 narrow panel", "Math.min(372, Math.max(260, Screen.width" in nc)
check("F6 plain text", card.count("textFormat: Text.PlainText")>=2)
# F7 RTL/i18n
check("F7 qsTr clock", 'labelText: qsTr("Clock")' in nc)
check("F7 mirroring", "LayoutMirroring.enabled" in nc)
check("F7 mirrored alignment", "Text.AlignRight" in card)
# F8/F9 solid + single veil
check("F8 solid gate", "reduceTransparency || Theme.increaseContrast" in card)
check("F9 no glass veil rect", "color: Theme.glass\n" not in card and "color: Theme.glass }" not in card)
check("F8 edge gated", "GlassEdge" in card and "visible: !card._solid" in card)
# F10 dead code
check("F10 no glassPill in card", "glassPill" not in card)
check("F10 no piece shadow", "pieceShadow" not in card)
check("F10 interactive reset", "onInteractiveChanged" in card)
print(f"{n-len(fails)}/{n} pass" if not fails else f"{len(fails)} FAIL")
print("ALL PASS" if not fails else "FAILURES: "+", ".join(fails))
sys.exit(1 if fails else 0)
