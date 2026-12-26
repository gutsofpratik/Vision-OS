#!/usr/bin/env python3
"""Batch1042: Testing batch1039 F1-F10 shell GlassScrollBar."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails=[]; n=0
def check(name, cond):
    global n; n+=1
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
def read(p): return (ROOT/p).read_text()
s = read("shell/qml/GlassScrollBar.qml")
callers = {p: read(p) for p in [
 "shell/qml/AccessibilityPanel.qml","shell/qml/Launcher.qml",
 "shell/qml/NotificationCentre.qml","shell/qml/SearchOverlay.qml",
 "shell/qml/StageStrip.qml","shell/qml/WidgetsPanel.qml"]}
check("F1 hit area alive while scrollable (opacity-only hide)",
      "visible: bar.scrollable" in s and "visible: opacity" not in s)
check("F2 When-scrolling gates containsMouse+hovering",
      'Theme.scrollBars !== "When scrolling"' in s and "barArea.containsMouse" in s.split("shown:")[1].split("property bool hovering")[0].replace("\n"," ") and s.count('!== "When scrolling"')>=1 and "(Theme.scrollBars !== \"When scrolling\"\n                && (bar.hovering || barArea.containsMouse))" in s)
check("F3 hovering/drag reset + onCanceled",
      "onScrollableChanged" in s and "onCanceled" in s and "bar.hovering = false" in s)
check("F4 page press-and-hold repeats", "pageTimer" in s and "repeat: true" in s)
check("F5 invisible/fading bar does not steal clicks",
      "mouse.accepted = false" in s and "!bar.shown" in s)
check("F6 percent clamped, named per surface, range in description",
      "Math.max(0, Math.min(100" in s and "surfaceName" in s
      and all("surfaceName:" in c for c in callers.values()))
check("F7 thumb capped at bar height, wider hit, RTL caller anchors",
      "Math.min(bar.height" in s and "width: 14" in s
      and all("layoutDirection" in c.split("GlassScrollBar {")[1][:400] for c in callers.values()))
check("F8 cancelFlick + animated page (reduceMotion 0)",
      "cancelFlick()" in s and "scrollAnim" in s and "Theme.reduceMotion ? 0" in s)
check("F9 pressed ink + contrast-aware halo",
      "barArea.pressed ? 1" in s and "Theme.increaseContrast" in s and "Theme.tintedGlass" in s)
check("F10 right/middle ignored, wheel forwarded, Esc cancels drag, double guard",
      "Qt.RightButton" in s and "onWheel" in s and "onEscapePressed" in s and "_lastPageMs" in s)
print(f"{n-len(fails)}/{n} PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
