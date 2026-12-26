#!/usr/bin/env python3
# batch842: DarkSeg (Testing batch839 F1-F8) contract.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root/"apps/glass-camera/qml/Main.qml").read_text()
seg = q[q.index("component DarkSeg"):q.index("component FormatChip")]
checks = [
 ("F1 tab stop", "activeFocusOnTab: dseg.enabled" in seg),
 ("F1 keys", all(k in seg for k in ("Qt.Key_Left","Qt.Key_Right","Qt.Key_Home","Qt.Key_End"))),
 ("F1 focus ring", "dseg.activeFocus" in seg and "Theme.focusRing" in seg),
 ("F1 AT press", "Accessible.focusable: true" in seg and "Accessible.checkable: true" in seg and "onPressAction" in seg),
 ("F2 mode label", 'label: qsTr("Mode")' in q[q.index("id: modePillSeg"):q.index("id: modePillSeg")+400]),
 ("F3 recording disables", q.count("enabled: win.canCapture && !Camera.recording") >= 3),
 ("F4 whole-track hover/drag", "hoverEnabled: dseg.enabled" in seg and "_dragIndex" in seg and "onReleased" in seg and "onCanceled" in seg),
 ("F5 pill behaviour", "Behavior on x" in seg and "Theme.springMs" in seg),
 ("F5 equal cells+separator", "_cellW" in seg and "separator" in seg),
 ("F5 stable measure", "TextMetrics" in seg),
 ("F6 solidGlass/glassAlpha", "Theme.solidGlass" in seg and "Theme.glassAlpha" in seg and "Theme.increaseContrast" in seg),
 ("F6 no blanket fade", "opacity: dseg.enabled ? 1 : 0.4" not in seg),
 ("F6 host capsule solid", q.count("Theme.solidGlass ? 1") >= 2),
 ("F7 elide+cap", "elide: Text.ElideRight" in seg and "Math.min(120" in seg),
 ("F8 same-value guard", "if (!dseg.enabled || index < 0" in seg and "v === dseg.value" in seg),
]
bad=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(bad)}/{len(checks)} pass")
sys.exit(1 if bad else 0)
