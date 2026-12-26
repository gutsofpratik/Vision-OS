#!/usr/bin/env python3
"""PillButton batch744 F1-F10 structural tests (frontend batch747)."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
def read(p): return (ROOT / p).read_text(encoding="utf-8")
checks=[]
def ck(n,c): checks.append((n,bool(c)))
pb=read("shell/qml/PillButton.qml"); cc=read("shell/qml/ControlCentre.qml")
nc=read("shell/qml/NotificationCentre.qml"); wp=read("shell/qml/WidgetsPanel.qml")
ap=read("shell/qml/AccessibilityPanel.qml"); card=read("shell/qml/NotificationCard.qml")
# F1 topmost focus ring
ck("F1 focus ring rect", "id: focusRingRect" in pb and "border.width: 2" in pb)
ck("F1 ring above veil", "id: focusRingRect" in pb and pb.index("id: focusRingRect") > pb.index("GlassEdge"))
ck("F1 dead ternary gone", "? 1 : 1" not in pb)
# F2 enabled
ck("F2 area enabled gate", "enabled: root.enabled" in pb)
ck("F2 AT gate", "if (root.enabled) root.clicked()" in pb)
ck("F2 tab gate", "Theme.keyboardNavigation && root.enabled" in pb)
ck("F2 disabled label", "Theme.menuDisabledOpacity" in pb)
ck("F2 CC cascade gate", "enabled: win.detailStages[5] > 0.99" in cc)
# F3 dwell
ck("F3 dwell cancel press", "onPressed:" in pb and "root.dwellCancel()" in pb)
ck("F3 dwell suppress release", "dwellSuppressClick" in pb)
ck("F3 wheel cancels+passes", "onWheel:" in pb and "accepted = false" in pb)
ck("F3 screen stillness", "mapToItem(null" in pb)
# F4 keyboard
ck("F4 space arm/release", "spaceArmed" in pb and "Keys.onReleased" in pb)
ck("F4 modifier guard", "event.modifiers" in pb)
ck("F4 autorepeat guard", "event.isAutoRepeat" in pb)
ck("F4 esc cancel", "Keys.onEscapePressed" in pb)
ck("F4 no press-fire space", "Keys.onSpacePressed: root.clicked()" not in pb)
# F5 pressed visual
ck("F5 pressedVisual", "pressedVisual" in pb and "area.pressed && area.containsMouse" in pb)
# F6 AT
ck("F6 focusable", "Accessible.focusable: root.enabled" in pb)
ck("F6 checkable props", "property bool checkable" in pb and "Accessible.checked: root.checked" in pb)
ck("F6 click focuses", "forceActiveFocus" in pb)
ck("F6 NC focus checked", "checked: Notifications.focusMode" in nc)
ck("F6 widgets checked", "checked: win.editing" in wp)
ck("F6 listen checked", 'checked: System.dictationState === "recording"' in ap)
# F7 material
ck("F7 primary no backdrop", "!root.primary" in pb and "glassPill: (root.floating || root.onWallpaper) && !root.primary" in pb)
ck("F7 stale shadow comment gone", "casts the floating" not in pb)
ck("F7 compact standalone", "root.compact && !root.floating ? 16" in pb)
# F8 compact no backdrop canvas
ck("F8 compact veil-only", "!root.compact" in pb)
# F9 RTL/qsTr
ck("F9 dwell mirror", "LayoutMirroring.enabled" in pb)
ck("F9 anchor mirror", '"top-left"' in pb or "LayoutMirroring" in pb.split("anchorKind")[1][:120])
ck("F9 qsTr NC", 'qsTr("Clear all")' in nc and 'qsTr("Edit Widgets")' in nc)
ck("F9 qsTr widgets", 'qsTr("Add")' in wp)
ck("F9 qsTr card", 'qsTr("Snooze 15m")' in card and 'qsTr("Dismiss")' in card)
# F10 RM
ck("F10 RM fade snap", "Theme.reduceMotion ? 0 : Theme.fadeMs" in pb)
ck("F10 label behavior", pb.count("Theme.reduceMotion ? 0 : Theme.fadeMs") >= 2)
for n,c in checks: print(("PASS " if c else "FAIL ")+n)
bad=[n for n,c in checks if not c]
print(f"{len(checks)-len(bad)}/{len(checks)} pass")
sys.exit(1 if bad else 0)
