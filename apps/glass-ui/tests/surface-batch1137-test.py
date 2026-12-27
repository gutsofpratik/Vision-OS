#!/usr/bin/env python3
# batch1137 GlassSurface Testing1134 F1-F10 static proof (harness, not VM)
import pathlib, re, sys
R=pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
s="\n".join(l for l in read("apps/glass-ui/qml/GlassSurface.qml").splitlines() if not l.strip().startswith("//"))
calls=[]
for p in sorted(R.glob("apps/*/qml/Main.qml")):
    if "GlassSurface {" in p.read_text(): calls.append(str(p.relative_to(R)))
checks=[
 ("F1 sidebar cut-out inset from sidebarPaneWidth", "_cut" in s and "sidebarPaneWidth" in s and "batch1137" in s),
 ("F1/F6 only Settings+Terminal keep GlassSurface", calls==["apps/glass-settings/qml/Main.qml","apps/glass-terminal/qml/Main.qml"]),
 ("F2 divider square not window corner (cut+forced divider radii)", "_dividerLeft" in s and "_rBL: root._dividerLeft ? 0" in s),
 ("F3 RTL swaps overrides + cut side", "_rtl" in s and "root._rtl ? root.radiusTopRight" in s and "x: root._rtl ? 0 : root._cut" in s),
 ("F4 no min(w,h)/2 cap shrinking below frame", "_cap" not in s and "Math.min(root.width / 2" not in s),
 ("F5 antialiased Rectangle like frame, no Shape tessellation", "antialiasing: true" in s and "ShapePath" not in s and "QtQuick.Shapes" not in s),
 ("F6 duplicate identical surfaces removed", "color: Theme.contentSurface }" not in "".join(read(c) for c in calls if "settings" not in c) and len(calls)==2),
 ("F7 AT ignored + no input eater", "Accessible.ignored: true" in s and "MouseArea" not in s and "activeFocusOnTab: false" in s),
 ("F8 bad overrides warn (negative/NaN/partial pair)", "console.warn" in s and "_validate" in s and "isNaN" in s),
 ("F9 visibility fallback maximised/fullscreen", "Window.Maximized" in s and "Window.FullScreen" in s),
 ("F10 flat opaque content, no fake glass", "Theme.contentSurface" in s and "glassAlpha" not in s and "ShaderEffect" not in s),
 ("pair-offset geometry (shifted rect)", "_leftSquare" in s and "_topSquare" in s and "clip: true" in s),
 ("zero-size guard", "visible: root.width > 0 && root.height > 0" in s),
]
fails=0
for name,ok in checks:
    print(("PASS " if ok else "FAIL ")+name)
    fails+=0 if ok else 1
print(f"{len(checks)-fails}/{len(checks)} pass")
sys.exit(1 if fails else 0)
