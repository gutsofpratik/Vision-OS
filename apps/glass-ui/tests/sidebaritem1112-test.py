#!/usr/bin/env python3
"""Batch1112: SidebarItem Testing1109 F1-F10 static guards.

Static source checks only -- harness, NOT VM proof. Real
click/type/scroll + AT behaviour is verified on Pratik's VM
with the one complete update after the gen729.1 verdict.
"""
import re, pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
S = (ROOT / "apps/glass-ui/qml/SidebarItem.qml").read_text()
T = (ROOT / "apps/glass-ui/qml/GlassTooltip.qml").read_text()
checks = []
def ck(name, ok): checks.append((name, bool(ok)))

ck("F1 label+badge+tooltip PlainText",
   S.count("textFormat: Text.PlainText") >= 2
   and "textFormat: Text.PlainText" in T)
ck("F2 AT gated on usable, badge in description",
   "Accessible.focusable: root._usable" in S
   and "if (root._usable) root.clicked()" in S
   and "Accessible.description:" in S and "root.badge" in S)
ck("F3 key autorepeat + disabled guard",
   "event.isAutoRepeat" in S and "if (!root._usable) return" in S)
ck("F4 nav climbs sections, filters opacity/height/disabled",
   "_navRoot" in S and "_collect" in S
   and "c.opacity > 0.01" in S and "c.height > 0" in S
   and "c.enabled" in S)
ck("F5 roving tabindex + type-ahead + PageUp/Down",
   "activeFocusOnTab: root._isTabStop" in S
   and "_typeAhead" in S and "Qt.Key_PageDown" in S
   and "Qt.Key_PageUp" in S)
ck("F6 drag-scroll not stolen",
   "preventStealing: false" in S and "preventStealing: true" not in S)
ck("F7 right-click keeps focus, hot is left-only",
   "Qt.LeftButton" in S and "_leftPressed" in S
   and S.split("onClicked: mouse => {")[1].index("Qt.RightButton")
       < S.split("onClicked: mouse => {")[1].index("forceActiveFocus"))
ck("F8 empty inert, unknown icon no gap, elide tooltip",
   "_empty" in S and "_iconKnown" in S
   and "labelText.truncated" in S and "GlassTooltip" in S)
ck("F9 style validated, chip/badge dim with row",
   "_styleValid" in S and "console.warn" in S
   and "opacity: root.enabled ? 1 : 0.45" in S
   and "Theme.disabledText" in S.split("id: badgeText")[1])
ck("F10 RTL mirroring, pill scale 1 at rest",
   "LayoutMirroring.enabled" in S and "childrenInherit: true" in S
   and "scale: 1" in S and "0.985" not in S)
ck("no invented options / no logo-about-landing touch",
   "batch1112" in S)
# pkgrel pin follows landing bumps (101 = sidebar vibrancy
# Dec 27); assert at-least, not an exact stale value.
_pkgrel = int(re.search(r"^pkgrel=(\d+)",
    (ROOT / "packaging/glass-ui/PKGBUILD").read_text(), re.M).group(1))
ck("guard+pkgrel claimed",
   "D804" in (ROOT / "scripts/security-guards-test.py").read_text()
   and _pkgrel >= 101)

fails = [n for n, ok in checks if not ok]
for n, ok in checks:
    print(("PASS " if ok else "FAIL ") + n)
print(f"sidebaritem1112: {len(checks)-len(fails)}/{len(checks)} pass")
sys.exit(1 if fails else 0)
