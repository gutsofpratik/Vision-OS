#!/usr/bin/env python3
# batch1182: GlassPopupButton Testing1179 findings (2xP1 5xP2 3xP3).
# Static contract test: sheet popup grammar, pk-parity interaction.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
pop = (root/"apps/glass-ui/qml/GlassPopupButton.qml").read_text()
menu = (root/"apps/glass-ui/qml/GlassContextMenu.qml").read_text()
checks = [
 ("P1 header sheet-not-settings", "sheet" in pop and "replaces the four" not in pop and "Settings rows" in pop),
 ("P2 checked highlight start", "function openAt(x, y, initialIndex)" in menu and "menu.openAt(below.x, _openY," in pop),
 ("P2 keyboard Up/repeat/modifier", "Qt.Key_Up" in pop and "isAutoRepeat" in pop and "Qt.ControlModifier" in pop),
 ("P2 usable gates", "_usable" in pop and "activeFocusOnTab: root._usable" in pop and "hoverEnabled: root._usable" in pop),
 ("P2 press-drag-release", "onPressed:" in pop and "_dragRow" in pop and "menu.activate" in pop),
 ("P2 secondary/wheel owned", "Qt.RightButton" in pop and "Qt.MiddleButton" in pop and "WheelHandler" in pop),
 ("P2 focus return guarded", "_returnFocus" in pop and "onEnabledChanged" in pop and "Component.onDestruction" in pop),
 ("P2 label sync", "_display" in pop and "root.label = root._itemLabel(index)" in pop),
 ("P3 AT combobox", "Accessible.ComboBox" in pop and "Accessible.description" in pop and "Accessible.ignored" in pop),
 ("P3 null item safe", "_itemLabel" in pop and "e && e.label !== undefined" in pop),
 ("P3 width cap RTL flip tooltip", "264" in pop and "0.45" in pop and "LayoutMirroring" in pop and "_openY" in pop and "GlassTooltip" in pop),
 ("P3 material tokens", "Theme.focusRing" in pop and "Theme.appAccent" not in pop and "Theme.disabledGlyph" in pop and "Theme.pressScale" in pop and "Text.PlainText" in pop),
]
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
