#!/usr/bin/env python3
# batch1002: Testing batch999 F1-F10 static harness (NOT VM)
import pathlib,sys
r=pathlib.Path(__file__).resolve().parents[3]
q=(r/"apps/glass-installer/qml/Main.qml").read_text()
b=(r/"apps/glass-installer/src/backend.cpp").read_text()
checks=[
 ("F1 PillButton keyboard+AT","activeFocusOnTab: enabled" in q and "Keys.onSpacePressed" in q and "Accessible.role: Accessible.Button" in q),
 ("F1 Esc shortcut","Shortcut" in q and '"Escape"' in q),
 ("F2 vanished disk cleared","diskVanished" in q and "partVanished" in q),
 ("F3 next debounce","lastNavMs" in q and "400" in q),
 ("F3 double-click continues",q.count("onDoubleClicked")>=3),
 ("F4 position selected","positionViewAtIndex" in q and "availableTimeZoneIds" in b),
 ("F5 focus per step","function focusStep()" in q and "forceActiveFocus" in q),
 ("F6 sheet validation","maxOpGiB" in q and "sheetApplyEnabled" in q),
 ("F7 partition Flow","id: partFlow" in q),
 ("F8 log follow-tail+select","followTail" in q and "readOnly: true" in q and "selectByMouse: true" in q),
 ("F9 context menu","ctxMenu" in q and "Qt.RightButton" in q),
 ("F10 AT+RTL","LayoutMirroring.enabled" in q and q.count("Accessible.")>=12),
]
bad=0
for n,ok in checks:
 print(("PASS " if ok else "FAIL ")+n); bad+=not ok
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
