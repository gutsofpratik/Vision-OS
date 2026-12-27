#!/usr/bin/env python3
"""Preview batch1147 (Testing1144 F1-F10) static harness (NOT VM)."""
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
pv = (root/"apps/glass-files/qml/Preview.qml").read_text()
cpp = (root/"apps/glass-files/src/previewmain.cpp").read_text()
fails=[]; n=0
def check(name, cond):
    global n; n+=1
    if not cond: fails.append(name)
check("batch1147 marker", "batch1147" in pv and "batch1147" in cpp)
# F1 window-wide keys
for s in ['Shortcut { sequence: "Left"','Shortcut { sequence: "Right"',
          '"PgUp"','"PgDown"','"Home"','"End"','"Escape"',
          "scrollBy(", "zoomBy(", "_editing"]:
    check("F1 "+s, s in pv)
# F2 live prefs
for s in ["onGlassAlphaChanged","onReduceTransparencyChanged",
          "onIncreaseContrastChanged","onReduceMotionChanged"]:
    check("F2 "+s, s in pv)
# F3 zoom geometry uncapped + margins + label
check("F3 no fit cap", "Math.min(win.width - 48" not in pv)
check("F3 zoom scale", "win.dpi / 150" in pv and "fitWidth" in pv)
check("F3 content extent margins", "pageImg.height + 32" in pv)
check("F3 zoom label", "zoomPercent" in pv)
check("F3 ctrl wheel + dblclick", "Qt.ControlModifier" in pv and ("onDoubleClicked" in pv or "onDoubleTapped" in pv))
# F4 named states
for s in ["Image.Loading","Image.Error","EmptyState","Loading"]:
    check("F4 "+s, s in pv)
# F5 AT + tooltips
check("F5 accessibleNames", pv.count("accessibleName:") >= 4)
check("F5 tooltips", pv.count("GlassTooltip") >= 4)
check("F5 Accessible roles", pv.count("Accessible.role") >= 5)
# F6 mouse/selection/scrollbars/image zoom
for s in ["GlassContextMenu","selectByMouse","GlassScrollBar",
          "AnimatedImage","copyText"]:
    check("F6 "+s, s in pv)
check("F6 scrollbars x2", pv.count("GlassScrollBar") >= 2)
check("F6 copyText backend", "copyText" in cpp and "clipboard" in cpp)
# F7 narrow/RTL/long
for s in ["LayoutMirroring.enabled","DocPreview.path","Math.max(0,"]:
    check("F7 "+s, s in pv)
# F8 material
check("F8 toolbar scrolled bound", "scrolled:" in pv)
check("F8 no panelColor slab", "Theme.panelColor" not in pv)
check("F8 page hairline", "pageFrame" in pv)
# F9 reader perf/plain/tab
check("F9 PlainText", pv.count("textFormat: Text.PlainText") >= 6)
check("F9 ListView virtualised", "ListView" in pv and "readerRows" in pv)
check("F9 tab no-wrap", "tabRow" in pv)
# F10 lifecycle backend
for s in ["QFileSystemWatcher","QLockFile","startDetached",
          "saveViewState","viewState","fileChanged","raiseRequested"]:
    check("F10 "+s, s in cpp)
check("F10 qml restore/watch", "viewState()" in pv and "onFileChanged" in pv)
print(f"{n-len(fails)}/{n} pass")
for f in fails: print("FAIL", f)
sys.exit(1 if fails else 0)
