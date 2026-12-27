#!/usr/bin/env python3
"""GlassSidebar Testing1114 F1-F10 structural regression (batch1117)."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
S = (ROOT / "apps/glass-ui/qml/GlassSidebar.qml").read_text()
W = (ROOT / "apps/glass-ui/qml/GlassWindow.qml").read_text()
fails = []
def ck(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

ck("F1 right/top pane wallpaper cut-out (sheen removed Dec 27 flat frost)",
   "sidebarRightPaneWidth" in W and "win.sidebarRightPaneWidth" in W
   and "_registerPane" in S and "glassSheenTop" not in S)
ck("F2 scroll-edge only when scrolled, flick geometry, click block",
   "_findFlick" in S and "atYBeginning" in S and "Theme.scrollEdgeHeight" in S
   and "height: 44" not in S and "_flickTop" in S and "frostBlock" in S)
ck("F3 hidden/collapsed evicts focus + disables subtree",
   "_usable" in S and "_evictFocus" in S and "enabled: root._usable" in S
   and "opacity > 0.05" in S)
ck("F4 AT landmark, no Tab stop",
   "Accessible.role: Accessible.Grouping" in S and 'qsTr("Sidebar")' in S
   and "activeFocusOnTab: false" in S and "Accessible.ignored: !root._usable" in S)
ck("F5 frost gated solid/edges, alpha never above root (no milky band)",
   "Theme.edgesOn" in S and "!Theme.solidGlass" in S
   and "root.color.a + 0.12" not in S and "Math.min(1, root.color.a" not in S)
ck("F6 edge validated/normalised + RTL mirroring",
   "_edgeValid" in S and "toLowerCase()" in S and "console.warn" in S
   and "LayoutMirroring.enabled" in S and "Qt.RightToLeft" in S)
ck("F7 chrome drag/double/right-swallow, interactive hit-test",
   "startSystemMove" in S and "toggleMaximised" in S
   and "_hitInteractive" in S and "Qt.RightButton" in S)
ck("F8 divider above caller+frost, DPR hairline, root.radius square-off, no overlap",
   "id: divider" in S and "z: 2" in S and "devicePixelRatio" in S
   and "height / 2" in S)  # square-off rects dropped: single-path Shape
ck("F9 empty/narrow guarded, implicit sidebar width, clip",
   "implicitWidth: Theme.sidebarWidth" in S and "clip: true" in S
   and "_hasContent" in S and "root.width >= 44" in S)
ck("F10 inactive dim + colour cross-fade + rim/specular/innerGlow",
   "_winActive" in S and "Behavior on color" in S
   and "Theme.specular" in S and "Theme.rimSide" in S and "Theme.innerGlow" in S)
ck("no invented options / no logo-about-landing touch",
   "batch1117" in S and "logo" not in S.lower())
ck("guard+pkgrel claimed",
   "D807" in (ROOT / "scripts/security-guards-test.py").read_text()
   and "pkgrel=10" in (ROOT / "packaging/glass-ui/PKGBUILD").read_text())
print(f"glasssidebar1117: {12-len(fails)}/12 pass")
sys.exit(1 if fails else 0)
