#!/usr/bin/env python3
# batch942: Testing batch938 Notes F1-F10 static contract.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
s = (root/"apps/glass-notes/qml/Main.qml").read_text()
checks = [
 ("F1 flush before open", "function openNote(n) {\n        if (win.selectedId.length > 0 && win.selectedId !== n.id)\n            win.flushSave()" in s),
 ("F1 cancel pending on removal", "function cancelPendingSave()" in s and s.count("win.cancelPendingSave()")>=2),
 ("F2 tagchips visible in editor", "TagChips { visible: false" not in s and "TagChips { width: parent.width }" in s),
 ("F3 card right/middle/double", "acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton" in s and "onDoubleClicked" in s and "win.menuOpen = \"note\"" in s),
 ("F3 folder/smart/tag context", s.count("acceptedButtons: Qt.LeftButton | Qt.RightButton")>=3),
 ("F3 drag note to folder", "Drag.active" in s and "DropArea" in s and "drop.source.noteId" in s),
 ("F4 card arrows/delete/return-editor", "Keys.onDownPressed: win.moveSelection(1)" in s and "Keys.onDeletePressed: win.deleteSelected()" in s and "function moveSelection(delta)" in s),
 ("F5 menu focus+esc peel", "function closeMenu(restore)" in s and "function escapeLayer()" in s and "menuAnchor" in s),
 ("F6 shut guards", "if (win.selectedId.length === 0 || win.selectedShut()) return" in s and "onAccepted: if (!win.selectedShut())" in s and "win.menuOpen = \"\"\n            win.showToast(qsTr(\"Note locked\"))" in s),
 ("F7 cached list + search clear", "readonly property var filteredNotes: win.sortedNotes(win.rev)" in s and "model: win.filteredNotes" in s and "clearSearch" in s),
 ("F8 AT", "Accessible.selected: card.isSel" in s and "Accessible.description: win.cardSummary(card.modelData)" in s and s.count("Accessible.role: Accessible.AlertMessage")>=2),
 ("F9 RTL/locale/literal", "LayoutMirroring.enabled" in s and "toLocaleDateString" in s and "return win.folder\n    }" in s),
 ("F10 derived colours/RM", "#f3e2a0" not in s and "#e8b93e" not in s and "Theme.reduceMotion ? 0 : Theme.springMs" in s),
]
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
