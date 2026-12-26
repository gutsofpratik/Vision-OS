#!/usr/bin/env python3
# Frontend batch917: Testing batch913 NotificationCard remainder
# (F4 app-name + F6 mirroring base + F7 pill cap + right-click/AT
# already READY in batch652/672 -- not duplicated here).
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[2]
s = (root / "shell/qml/NotificationCard.qml").read_text()
checks = []
def ck(n, c): checks.append((n, bool(c)))
ck("F1 action row reserved, opacity only",
   "opacity: root.actionsShown ? 1 : 0" in s
   and "visible: root.hasActionPills" in s
   and "visible: cardHover.hovered || root.activeFocus" not in s)
ck("F2 banner keyboard route + badge tab + Esc close",
   "activeFocusOnTab: Theme.keyboardNavigation && root.inputReady" in s
   and "Keys.onEscapePressed" in s and "badge.activeFocus" in s)
ck("F3 no-default NC not a dead Button, 2px ring",
   "readonly property bool activatable" in s
   and "Accessible.StaticText" in s
   and "border.width: root.activeFocus ? 2 : 1" in s)
ck("F5 input gated until entered",
   "readonly property bool inputReady: root.entered > 0.9" in s
   and "Accessible.ignored: !root.inputReady" in s
   and "enabled: root.inputReady" in s)
ck("F6 RTL badge/dwell/text remainder",
   "root.rtl ? parent.width - 16 : -6" in s
   and s.count("horizontalAlignment: Text.AlignLeading") >= 2)
ck("F7 time elide cap, header width floored",
   "width: Math.min(timeText.implicitWidth, 80)" in s
   and "Math.max(0, parent.width - timeText.width - 19)" in s)
ck("F8 single glassStrong veil",
   s.count("color: Theme.glassStrong") == 1)
ck("F9 icon fileUrl + PreserveAspectCrop + inset tile",
   "Theme.fileUrl(root.iconPath)" in s
   and "fillMode: Image.PreserveAspectCrop" in s
   and '"file://" + root.iconPath' not in s)
ck("F10 empty summary hidden + dwell re-arm",
   'visible: text !== ""' in s.split("Text { text: root.item.summary")[1][:400]
   and "onCentreOpenChanged" in s)
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{sum(o for _,o in checks)}/{len(checks)}")
sys.exit(0 if all(o for _, o in checks) else 1)
