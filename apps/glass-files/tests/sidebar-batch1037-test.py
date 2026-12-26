#!/usr/bin/env python3
# batch1037: Files Sidebar whole surface (Testing batch1034 F1-F10).
import pathlib, sys
repo = pathlib.Path(__file__).resolve().parents[3]
s = (repo/"apps/glass-files/qml/Sidebar.qml").read_text()
m = (repo/"apps/glass-files/qml/Main.qml").read_text()
checks = [
 ("F1 pseudo volume row not tabbable/AT/activatable",
  "activeFocusOnTab: !volItem.pseudo" in s and "Accessible.focusable: !volItem.pseudo" in s),
 ("F2 roving arrows/Home/End/type-ahead + saved Enter",
  "_rowKeys" in s and "Qt.Key_Up" in s and "Qt.Key_Down" in s and "Qt.Key_Home" in s
  and "Qt.Key_End" in s and "_typeAhead" in s and "_tabStop" in s
  and s.count("Keys.onEnterPressed") >= 4),
 ("F3 focus scrolls row into view",
  "_ensureVisible" in s and "onActiveFocusChanged" in s and "contentY" in s),
 ("F4 volume selection guarded by tag/special",
  "readonly property bool selected:" in s and "root.model.tagFilter.length === 0" in s
  and "root.model.specialMode.length === 0" in s and "volItem.selected" in s),
 ("F5 right/middle menus existing actions + double guard",
  "Qt.RightButton" in s and "Qt.MiddleButton" in s and "rowMenu" in s
  and "openInNewTab" in s and "onOpenInNewTab" in m and "_once(" in s
  and "isAutoRepeat" in s),
 ("F6 free-space AT + eject busy/focus hand-off",
  "Accessible.description:" in s and "free" in s and "ejecting" in s
  and "computerRow" in s and "Ejecting" in s),
 ("F7 duplicate identity: case-fold tags, saved index+case-insensitive, volume mount AT",
  "toLowerCase()" in s and "pendingIndex" in s
  and "activeSavedSearch.toLowerCase()" in s and "modelData.mount" in s),
 ("F8 dead empty texts gone + collapsible sections",
  "No tags yet." not in s and "None yet" not in s and "_hideTags" in s
  and "qsTr(\"Hide\")" in s and "qsTr(\"Show\")" in s),
 ("F9 one focusRing grammar + label anchor + elide tooltip",
  "Theme.focusRingWidth" in s and "border.color: savedItem.activeFocus" not in s
  and "freeText.visible ? freeText.left" in s and "GlassTooltip" in s
  and "truncated" in s),
 ("F10 RTL mirroring + scan AT live text",
  "LayoutMirroring.enabled" in s and "Qt.RightToLeft" in s
  and "Accessible.role: Accessible.StaticText" in s),
]
fails=[]
for name,ok in checks:
    print(("PASS " if ok else "FAIL ")+name)
    if not ok: fails.append(name)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
