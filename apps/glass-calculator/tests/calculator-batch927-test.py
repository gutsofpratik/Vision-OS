#!/usr/bin/env python3
# Batch927: Testing batch923 F1-F10 static regression checks (harness, NOT VM).
import pathlib, re, sys
src=(pathlib.Path(__file__).resolve().parents[1]/"qml/Main.qml").read_text()
checks=[]
def ck(name,cond): checks.append((name,bool(cond)))
ck("F1 calcKey forwarding + mode-aware returnFocus", "function calcKey(event, fromCatcher)" in src and "function returnFocus()" in src and src.count("win.forwardKey(event)")>=4 and "onDismissed: { win.menuOpen = false; win.returnFocus() }" in src)
ck("F2 notes ensure-visible + contentWidth + scrollbar", "onCursorRectangleChanged" in src and "contentWidth: Math.max(width, notesEdit.width)" in src and "notesScrollThumb" in src)
ck("F3 per-mode minimums incl tape", "minimumWidth: win.baseSize().w + win.tapeW" in src and "minimumHeight: win.baseSize().h" in src)
ck("F4 display AT + right-click copy", src.count("Accessible.role: Accessible.AlertMessage")>=2 and "id: mainDisplay" in src and "acceptedButtons: Qt.RightButton" in src and "win.copyDisplay()" in src)
# F5 every Text { sink PlainText
texts=len(re.findall(r"\bText \{",src)); plains=src.count("textFormat: Text.PlainText")
ck(f"F5 PlainText all Text sinks ({plains}/{texts})", texts>0 and plains>=texts and "textFormat: TextEdit.PlainText" in src)
ck("F6 setMode gate + validated restore + rpn cleared in programmer", "function validMode(m)" in src and 'm === "convert" && win.mode === "programmer"' in src and "win.rpn = false" in src and "[8, 10, 16].indexOf(win.progBase)" in src)
ck("F7 prog div0/shift error + paste cap + base subscript", "division by zero" in src and "shift count out of range" in src and "paste exceeds" in src and "progBaseSubscript" in src)
ck("F8 strict convert + INR default + unit roving/scrollbar", "function parseStrictNumber" in src and 'rateCodeInput.text.trim().toUpperCase() || "INR"' in src and "activeFocusOnTab: unitRow.selected" in src and "fromScrollThumb" in src)
ck("F9 RTL mirroring + IC op keys", src.count("LayoutMirroring.enabled")>=3 and "Theme.increaseContrast ? \"#b25e00\"" in src)
ck("F10 tape roving/delete-focus + mainArea follows sidebar + toggle anchored", "activeFocusOnTab: tapeRow.index === tapeList.currentIndex" in src and "function deleteTapeRow" in src and "width: Math.max(0, parent.width - tapeSidebar.width)" in src and "win.showTape ? win.tapeW - width - 10 : 78" in src)
# Dec 30 photo: full-height sidebar material (no transparent
# titlebar strip), narrower than keypad, toggle inside seam.
ck("F11 sidebar full-height material + 152 width", "anchors.fill: parent; anchors.topMargin: 44" not in src and "squareTop: true" not in src and "tapeW: showTape ? 152 : 0" in src and "width: win.showTape ? win.tapeW : 0" in src and "anchors.topMargin: 56" in src and "y: 44; height: parent.height - 44" in src)
ck("F11 mode glyph 20 + equals label", 'name: "calculator"' in src and "width: 20; height: 20" in src and 'k("=", "eq", "eq")' in src)
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{sum(ok for _,ok in checks)}/{len(checks)}")
sys.exit(0 if all(ok for _,ok in checks) else 1)
