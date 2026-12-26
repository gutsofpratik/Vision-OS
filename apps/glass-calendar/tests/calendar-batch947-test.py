#!/usr/bin/env python3
# batch947 static gate (harness NOT VM)
import pathlib,sys
s=pathlib.Path("apps/glass-calendar/qml/Main.qml").read_text()
checks=[
 ("F1 dirty guard", "editorDirty" in s and "discardDialog" in s and "requestCloseEditor" in s),
 ("F1 shortcut modal guard", s.count("enabled: !win.modalOpen")>=8),
 ("F2 clamped month move", "moveSelectedToMonth" in s and "dir * 28" not in s),
 ("F3 duplicate exact", "win.inspectorNotes()" in s and "insEvNotes.text" in s.split("function inspectorNotes")[1][:900] and "win.editorExdates" in s.split("function duplicateInspector")[1][:900]),
 ("F4 uncapped lanes", "Math.min(lane, 2)" not in s and "maxConcurrent" in s),
 ("F5 select/right/delete", "selectedEventKey" in s and "openEventMenu" in s and "Keys.onDeletePressed" in s),
 ("F6 search cache+keys", "searchResults" in s and s.count("Calendar.search(win.query)")==1 and "focusSearchHit" in s),
 ("F7 picker focus/arrows", "pickerAnchor" in s and "focusPickerSibling" in s and "tzAnchor" in s),
 ("F8 contrast/no forced accent", 'Theme.accent = "#ff453a"' not in s and "pillTextColor" in s),
 ("F9 AT/tooltip/live", "Accessible.selected" in s and "eventDescription" in s and "Accessible.role: Accessible.AlertMessage" in s and s.count("GlassTooltip")>=6),
 ("F10 RTL/locale", "LayoutMirroring.enabled" in s and "Qt.locale().timeFormat" in s and "firstDayOfWeek" in s),
]
bad=0
for n,ok in checks:
 print(("PASS " if ok else "FAIL ")+n); bad+=0 if ok else 1
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
