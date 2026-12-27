#!/usr/bin/env python3
# batch1102 guards: Testing1099 F1-F10 TrafficLights. Static only.
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
tl = read("apps/glass-ui/qml/TrafficLights.qml")
th = read("apps/glass-ui/qml/Theme.qml")
rem = read("apps/glass-reminders/qml/Main.qml")
txt = read("apps/glass-text/qml/Main.qml")
wri = read("apps/glass-writer/qml/Main.qml")
checks = [
 ("F1 menu/Alt honour auto contract", "_menuAction" in tl and "if (!root.autoWindowActions)" in tl),
 ("F1 plain-window fallback", "w.close()" in tl and "showMinimized" in tl and "typeof root.win.closeWindow" in tl),
 ("F2 fullscreen gated+Exit label", "Exit Full Screen" in tl and "enabled: root.fullScreenEnabled" in tl),
 ("F2 empty Tile disabled, restore gated", "enabled: root._tileItems.length > 0" in tl and 'root.win._tileZone !== ""' in tl),
 ("F2 Fill/Centre deduped from Tile", '_tileItems' in tl and 'i.action !== "app:tile-fill"' in tl),
 ("F3 repeat guard+space release+Esc", "isAutoRepeat" in tl and "Keys.onReleased" in tl and "_spaceArmed" in tl),
 ("F3 arrows/Home/End/menu key", "Qt.Key_Left" in tl and "Qt.Key_Home" in tl and "Qt.Key_Menu" in tl and "Qt.Key_F10" in tl),
 ("F4 Reminders one cluster per state", rem.count("TrafficLights {") == 2),
 ("F4 hidden copies not tabbable", "_shown" in tl and "activeFocusOnTab: dot._tabbable" in tl),
 ("F5 all buttons+wheel swallowed", "Qt.AllButtons" in tl and "onWheel" in tl),
 ("F5 long-press cancels, Alt opens menu", "area._longPressed = true" in tl and "AltModifier" in tl and "root.openZoomMenu()" in tl),
 ("F5 modified red/yellow ignored, double latch", "_modified" in tl and "_lastMs" in tl),
 ("F6 hover margin=hit fringe, pressed containsMouse", "margin: 8" in tl and "area.containsMouse" in tl and "hoverEnabled: true" in tl),
 ("F7 inactive hover lights, disabled absorbs", "root.clusterHover || dot.activeFocus" in tl and "enabled: true" in tl),
 ("F7 focus cleared when untabbable", "on_TabbableChanged" in tl),
 ("F8 AT description+modified dot", "Accessible.description" in tl and "documentModified" in tl),
 ("F8 modified wired Text+Writer", txt.count("documentModified:") == 2 and "documentModified: win.dirty" in wri),
 ("F9 inset token, ring tokens, green anchor, RTL pinned",
  "trafficLightInset" in th and "Theme.focusRingOffset" in tl and "discs.itemAt(2)" in tl and "LayoutMirroring.enabled: false" in tl),
 ("F10 rim/specular/off contrast/glyph ink",
  "Theme.rimBottom" in tl and "Theme.specular" in tl and "trafficOff" in th and "0.72" in tl),
]
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"\n{len(fails)} failure(s)" if fails else "\nall trafficlights1102 guards pass")
sys.exit(1 if fails else 0)
