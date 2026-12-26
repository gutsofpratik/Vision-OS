#!/usr/bin/env python3
# batch1052: GlassSidebarToggle whole-surface (Testing batch1049 F1-F10).
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
tog = read("apps/glass-ui/qml/GlassSidebarToggle.qml")
btn = read("apps/glass-ui/qml/GlassIconButton.qml")
tip = read("apps/glass-ui/qml/GlassTooltip.qml")
grp = read("apps/glass-ui/qml/GlassGroup.qml")
side = read("apps/glass-ui/qml/GlassSidebar.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
prefs_h = read("apps/glass-ui/src/glasspreferences.h")
prefs_c = read("apps/glass-ui/src/glasspreferences.cpp")
checks = []
def ck(name, ok): checks.append((name, bool(ok)))
# F1 central per-app persistence (no caller rework)
ck("F1 prefs sidebar state API", "sidebarState" in prefs_h and "setSidebarState" in prefs_h
   and "applicationName" in prefs_c)
ck("F1 toggle restores+persists", "Prefs.sidebarState()" in tog and "Prefs.setSidebarState" in tog)
ck("F1 width persisted", "sidebarWidthState" in prefs_h and "setSidebarWidthState" in prefs_h)
# F2 shortcut + tooltip names it
ck("F2 Ctrl+Meta+S shortcut", 'sequence: "Ctrl+Meta+S"' in tog)
ck("F2 tooltip names shortcut", "Ctrl+\\u2318S" in tog or "Ctrl+⌘S" in tog)
# F3 state cue eye+AT
ck("F3 glyph weight state", 'glyphWeight: root.sidebarOpen ? "fill" : "bold"' in tog and "glyphWeight" in btn)
ck("F3 AT description state", "Accessible.description" in tog and "Sidebar is shown" in tog)
# F4 flipped tooltip stays visible
ck("F4 tip reshow opt-in", "tipReshowOnActivate: true" in tog and "tipReshowOnActivate" in btn)
# F5 invariants enforced + caller audit
ck("F5 enforce invariants", "_enforce" in tog and "onSelectedChanged" in tog)
callers = []
for p in sorted(R.glob("apps/*/qml/Main.qml")):
    t = p.read_text()
    for m in re.finditer(r"GlassSidebarToggle\s*\{([^}]*)\}", t, re.S):
        callers.append((str(p.relative_to(R)), m.group(1)))
ck("F5 11 callers", len(callers) == 11)
bad = [c for c,b in callers if re.search(r"\b(icon|label|selected|glyphSize|onClicked)\s*:", b)]
ck("F5 no caller overrides banned props", not bad)
ck("F5 no empty toolTip caller", all('toolTip: ""' not in b for _,b in callers))
# F6 mouse does not steal focus; Esc to next, not nowhere
ck("F6 mouseFocus opt-out", "mouseStealsFocus: false" in tog and "mouseStealsFocus" in btn)
ck("F6 escape focus next", "escapeFocusNext: true" in tog and "escapeFocusNext" in btn)
# F7 arrows collapse/expand RTL-aware + Home/End
ck("F7 arrow toggle", "horizontalArrow" in btn and "onHorizontalArrow" in tog
   and "RightToLeft" in tog)
ck("F7 Home/End", "Key_Home" in btn and "Key_End" in btn)
ck("F7 mirroring", "LayoutMirroring.enabled" in tog)
# F8 draggable divider + secondary/wheel swallow
ck("F8 divider drag", "SplitHCursor" in side and "Theme.sidebarWidth" in side
   and "property int sidebarWidth" in theme)
ck("F8 swallow secondary", "swallowSecondary: true" in tog and "onWheel" in btn
   and "RightButton" in btn)
# F9 tooltip edge clamp
ck("F9 tooltip clamp", "_place" in tip and "mapToItem" in tip)
# F10 capsule follows glassAlpha in light too
ck("F10 group alpha follows glassAlpha", "glassAlpha" in grp and "0.92" not in grp)
fails = [n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
