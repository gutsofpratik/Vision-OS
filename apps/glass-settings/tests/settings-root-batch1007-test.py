#!/usr/bin/env python3
# batch1007 Settings root whole-surface (Testing batch1004 F1-F10)
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
m = (root/"apps/glass-settings/qml/Main.qml").read_text()
b = (root/"apps/glass-settings/src/settingsbackend.cpp").read_text()
checks = [
 ("F1 nav clears search centrally", "function clearSearch()" in m and m.count("win.clearSearch()")>=3),
 ("F2 dedupe+display+sub landing", "hits.contains(label)" in b and b.count('"Wallpaper › Desktop picture"')==1 and "displayHit" in m and "wifi-known" in m and "pendingSub" in m and "searchTargetRow" in m),
 ("F3 sidebar arrows/one tab/cmdF/reveal", "moveSidebar" in m and "Keys.onDownPressed" in m and "activeFocusOnTab: win.pane === item.modelData" in m and 'sequence: "Ctrl+F"' in m and "revealSidebar" in m and "typeAhead" in m),
 ("F4 dblclick guard+shield", "navGuard" in m and "clickShield" in m and "onDoubleClicked" in m),
 ("F5 search down/esc/focus follows", "hitIndex" in m and "Keys.onDownPressed" in m and "searchInput.forceActiveFocus()" in m and "forceActiveFocus()" in m),
 ("F6 history sub+manual clears forward", "pane: win.pane, sub:" in m and "manualNav" in m),
 ("F7 pressed containsMouse+left only+overshoot", m.count("pressed &&")>=3 and m.count("acceptedButtons: Qt.LeftButton")>=4 and "DragOverBounds" in m),
 ("F8 selection persists/profile/update", "search.text.length === 0\n                                          ? Qt.darker" not in m and 'win.pane === "Users"' in m and "updateSelected" in m),
 ("F9 help not floating+error+debounce", "helpErrorBanner" in m and "Backend.helpError" in m and "helpGuard" in m and "anchors.bottomMargin: 14; z: 5" not in m),
 ("F10 tooltip/rtl/grapheme/res reset", "ToolTip" in m and "LayoutMirroring" in m and "firstGrapheme" in m and "resFlick.contentY = 0" in m),
 ("guard D519", "D519" in (root/"scripts/security-guards-test.py").read_text()),
 ("pkgrel150", "pkgrel=150" in (root/"packaging/glass-settings/PKGBUILD").read_text()),
]
bad=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(bad)}/{len(checks)}")
sys.exit(1 if bad else 0)
