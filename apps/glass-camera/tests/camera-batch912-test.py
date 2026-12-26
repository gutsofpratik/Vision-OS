#!/usr/bin/env python3
# Frontend batch912: Testing batch908 F2-F10 (F1 PlainText is
# Security batch776 READY, deliberately not duplicated here).
import pathlib, sys
q = pathlib.Path(__file__).resolve().parents[1].joinpath("qml/Main.qml").read_text()
checks = [
 ("F2 focus restore panel/viewer", "function closePanel()" in q and "gearBtn.forceActiveFocus()" in q and "function closeViewer()" in q and "lastThumb.forceActiveFocus()" in q),
 ("F3 bare shortcuts guarded+announced", q.count("win.focusIsBare()") >= 8 and "function announce(" in q and "!!win.device" in q),
 ("F4 no click-to-close, context menu", "z: -1\n                    onClicked: win.viewing = null" not in q and "recentMenu" in q and "Qt.RightButton" in q),
 ("F5 AT roles, no Accessible.Alert role", "Accessible.role: Accessible.Alert\n" not in q and q.count("Accessible.AlertMessage") >= 5),
 ("F6 narrow rows wrap", q.count("Flow { width: parent.width") >= 3 and "Math.max(180, parent.width - 640)" in q),
 ("F7 glass capsule material", q.count("GlassCapsule {") >= 2 and "Qt.rgba(0.08, 0.08, 0.11" not in q),
 ("F8 prev/next clamp+position", "viewingIndex" in q and "% list.length" not in q and "of %2" in q),
 ("F9 labels/tooltips/shortcuts prose", 'label: qsTr("Mode")' in q and q.count("GlassTooltip") >= 3 and "Shortcuts: G grid" in q),
 ("F10 RTL mirroring", "LayoutMirroring.enabled" in q and "LayoutMirroring.childrenInherit" in q),
]
bad=0
for name,ok in checks:
    print(("PASS " if ok else "FAIL ")+name); bad += 0 if ok else 1
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
