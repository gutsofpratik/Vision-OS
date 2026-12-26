#!/usr/bin/env python3
"""batch817 structural checks for Mission Control (Testing batch814 F1-F8).
Harness only: reads QML/config/C++ text, never runs KWin. NOT VM proof."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root/"effects/glass-mission-control/contents/ui/main.qml").read_text()
xml = (root/"effects/glass-mission-control/contents/config/main.xml").read_text()
cpp = (root/"shell/src/systemcontroller.cpp").read_text()
fails=[]
def check(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
# F1 drag strand + covered close
check("F1 home position restored on cancelled drop", "restoreHome" in qml and "homeX" in qml)
check("F1 close button above drag area", bool(re.search(r"closeBtn[\s\S]{0,400}z:\s*20", qml)))
check("F1 Esc cancels drag before hide", "cancelDrag" in qml)
# F2 keyboard/AT
check("F2 up/down/tab/space keys", all(s in qml for s in ["onUpPressed","onDownPressed","onTabPressed","Key_Space"]))
check("F2 first Left wraps to last", "keyboardIndex < 0 ? n - 1" in qml)
check("F2 Accessible roles/names", qml.count("Accessible.") >= 8)
check("F2 distinct keyboard ring", "keyboardRing" in qml)
check("F2 ctrl+left/right space switch", "ControlModifier" in qml)
# F3 scale
check("F3 strip shrinks/scrolls", "stripTileW" in qml and "Flickable" in qml)
check("F3 plus disabled at cap + drop refused", "atDesktopCap" in qml and "drop.accepted = false" in qml)
check("F3 grid floor size", "Math.max(120" in qml or "minThumbW" in qml)
check("F3 snap row scales", "zoneW" in qml)
# F4 stale targets
check("F4 prune stale targets", "pruneTargets" in qml)
check("F4 on-all-spaces marked", "onAllSpaces" in qml and "All Spaces" in qml)
# F5 grammar
check("F5 wheel switches space", "WheelHandler" in qml)
check("F5 double-click guard after hide", "hideGuardUntil" in qml)
check("F5 current vs selected distinct", "isCurrent" in qml and "currentRing" in qml)
# F6 snap
check("F6 snap target named", "snapTargetName" in qml)
check("F6 tileable check", "isTileable" in qml and "resizeable" in qml)
check("F6 fill is work area + restore saved", "restoreGeometry" in qml and "savedGeometry" in qml)
# F7 appearance
check("F7 config appearance keys", all(k in xml for k in ["DarkAppearance","GlassAlpha","ReduceTransparency","IncreaseContrast","ReduceMotion"]))
check("F7 shell syncs appearance keys", all(k in cpp for k in ["DarkAppearance","GlassAlpha","ReduceMotion"]))
check("F7 clear truly clear + RT/RM read", "clearGlass" in qml and "reduceMotion" in qml and "reduceTransparency" in qml)
check("F7 wallpaper URL encoded + light fallback", "encodeURIComponent" in qml and "glass-first-light-light" in qml)
# F8 text/RTL
check("F8 caption fallback + PlainText", "captionFor" in qml and qml.count("textFormat: Text.PlainText") >= 4)
check("F8 RTL mirroring", "LayoutMirroring" in qml)
check("F8 space name elides", bool(re.search(r"spaceName[\s\S]{0,600}elide", qml)))
print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
