#!/usr/bin/env python3
# batch1162 GlassTextField Testing1159 F1-F10 static harness (NOT VM)
import pathlib,sys
R=pathlib.Path(__file__).resolve().parents[3]
s=(R/"apps/glass-ui/qml/GlassTextField.qml").read_text()
def site(p): return (R/p).read_text()
checks=[
 ("F1 AT on input", "Accessible.role: Accessible.EditableText" in s.split("TextInput {")[1] and "Accessible.description" in s and "Password" in s and "Read only" in s),
 ("F2 padding press", "id: pressArea" in s and "positionAt" in s),
 ("F3 clear AT/key/no-jump", "Clear search" in s and "_reserveClear: root.clearButton" in s and "Accessible.onPressAction" in s),
 ("F4 right/middle/wheel", "GlassContextMenu" in s and "MiddleButton" in s and "onWheel" in s),
 ("F5 Esc", "Keys.onEscapePressed" in s and "_focusText" in s),
 ("F6 readOnly/invalid", "acceptableInput" in s and "_invalidShown" in s and "cursorVisible" in s),
 ("F7 tab select", "selectAll()" in s and "_keyboardFocus" in s),
 ("F8 RTL", "LayoutMirroring.enabled" in s and "ElideLeft" in s),
 ("F9 narrow clamp", "Math.max(0" in s and "_leftPad" in s),
 ("F10 search fill/sites", "root.search ? Theme.capsuleHover" in s and all("search: true; clearButton: true" in site(p) or "search: true\n" in site(p) for p in ["apps/glass-contacts/qml/Main.qml","apps/glass-maps/qml/Main.qml","apps/glass-podcasts/qml/Main.qml","apps/glass-reminders/qml/Main.qml","apps/glass-weather/qml/Main.qml"])),
 ("passes kept", "_live" in s and "function paste()" in s and "Theme.selection" in s),
]
bad=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(bad)}/{len(checks)}")
sys.exit(1 if bad else 0)
