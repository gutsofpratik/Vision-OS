#!/usr/bin/env python3
"""batch1047 static test: Terminal ToolBtn F1-F10 (Testing batch1044).
Harness/static only -- NOT VM proof."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root / "apps/glass-terminal/qml/Main.qml").read_text()
btn = q[q.index("component ToolBtn"):q.index("// Navy content fills")]
checks = []
def chk(name, ok): checks.append((name, bool(ok)))
chk("F1 mouse click does not steal focus",
    "forceActiveFocus(); btn.clicked" not in btn
    and "_hadFocus" in btn and "win.focusActive()" in btn)
chk("F2 arm-on-press fire-on-release, no auto-repeat",
    "_heldKey" in btn and "isAutoRepeat" in btn
    and "Keys.onReleased" in btn
    and "Keys.onSpacePressed: if (btn.enabled) btn.clicked()" not in btn)
chk("F3 focus+tip relinquished on hide/disable",
    "_relinquishFocus" in btn and "onVisibleChanged" in btn
    and "onEnabledChanged" in btn and "win.tipOwner === btn" in btn)
chk("F4 checked fill survives disabled (muted)",
    re.search(r"btn\.selected\s*\?\s*Qt\.rgba\(win\.profileAccent\.r.*?btn\._live \? 0\.38 : 0\.18", btn, re.S))
chk("F5 arrows + Esc grammar",
    "_moveFocus" in btn and "Qt.Key_Left" in btn and "Qt.Key_Right" in btn
    and "Qt.Key_Escape" in btn)
chk("F6 capsule/panel honour Clear/Tinted glassAlpha",
    "Theme.glassAlpha" in q and "_glassGa" in q
    and "Qt.rgba(0.11, 0.11, 0.12, 0.86)" not in q
    and "Qt.rgba(1, 1, 1, 0.94)" not in q)
chk("F7 disabled tooltip with reason",
    "disabledReason" in btn and "hoverEnabled: true" in btn
    and q.count("disabledReason:") >= 5
    and "property bool live: true" in btn and q.count("live:") >= 5)
chk("F8 tooltip 450ms + geometry dismiss",
    "interval: 450" in btn and "onXChanged" in btn and "onYChanged" in btn)
chk("F9 RTL mirroring + PlainText wrapping tooltip",
    "LayoutMirroring.enabled: win.rtl" in q
    and "textFormat: Text.PlainText" in q
    and 'win.rtl ? "chevron-right" : "chevron-left"' in q
    and "wrapMode: Text.Wrap" in q)
chk("F10 icon/glyph XOR, empty guard, swallow R/M/wheel, hit margins",
    "btn.icon.length > 0 && btn.glyph.length === 0" in btn
    and "Qt.RightButton" in btn and "Qt.MiddleButton" in btn
    and "onWheel" in btn and "anchors.margins: -2" in btn
    and 'qsTr("Tool button")' in btn)
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
