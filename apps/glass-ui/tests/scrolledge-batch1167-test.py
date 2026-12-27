#!/usr/bin/env python3
# batch1167: GlassScrollEdge whole-surface (Testing batch1164 F1-F10).
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
edge = read("apps/glass-ui/qml/GlassScrollEdge.qml")
bar = read("apps/glass-ui/qml/GlassToolbar.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
side = read("apps/glass-ui/qml/GlassSidebar.qml")
fonts = read("apps/glass-fonts/qml/Main.qml")
writer = read("apps/glass-writer/qml/Main.qml")
checks = []
def ck(n, ok): checks.append((n, bool(ok)))
ck("F1 inactive by default (no at-rest wash)", "property bool active: false" in edge and "property bool scrolled: false" in bar)
ck("F2 frost alpha follows Clear/Tinted glassAlpha, source alpha kept", "glassAlpha" in theme.split("property color scrollEdgeFrost")[1][:300] and "_frost.a" in edge and "0.72)" not in edge)
ck("F3 proportional strength, continuous callers", "property real strength" in edge and "Math.max(0, Math.min(1, strength))" in edge and fonts.count("strength:") >= 2 and writer.count("strength:") >= 2 and "contentY > 4" not in fonts and "contentY > 4" not in writer)
ck("F4 mirrored gradient stops", "_bottom ? 0.75 : 0.25" in edge and "_bottom ? 0.25 : 0.75" in edge)
ck("F5 height clamped to half pane", "parent.height / 2" in edge and "implicitHeight: Theme.scrollEdgeHeight" in edge)
ck("F6 bottom corner inset + sidebar height token", "_cornerInset" in edge and "Theme.windowRadius" in edge and side.count("height: Theme.scrollEdgeHeight") == 2)
ck("F7 toolbar does not override visible", "visible:" not in bar and "visible: opacity > 0.01" in edge)
ck("F8 edge value validated", 'edge !== "top" && edge !== "bottom"' in edge and "console.warn" in edge)
ck("F9 implicit width from parent", "implicitWidth: parent" in edge)
ck("F10 disabled hides frost", "enabled ?" in edge)
ck("passes kept: no input theft, AT ignored", "MouseArea" not in edge and "Accessible.ignored: true" in edge and "reduceMotion" in edge)
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{sum(ok for _,ok in checks)}/{len(checks)}")
sys.exit(0 if all(ok for _,ok in checks) else 1)
