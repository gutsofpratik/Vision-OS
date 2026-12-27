#!/usr/bin/env python3
"""Guard: no app toolbar right cluster under the injected tile button.

GlassWindow injects a 28px Columns3 tile button at titlebar
rightMargin 10, z 9995, over every app. An app whose own right
toolbar cluster ends at rightMargin < 54 gets the two glyphs
superimposed -- Calculator's mode button read as a garbled/doubled
icon (Pratik, Dec 26 and again Dec 27 on gen731.1). The reserve
convention is rightMargin 54 (Monitor/Clock rows already used it).
This guard pins the toolbar clusters fixed in that sweep; adding a
new app toolbar means adding its cluster here at margin >= 54.
"""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
fail = 0
def check(ok, what):
    global fail
    if not ok:
        print("GUARD FAIL:", what); fail = 1

# app -> distinctive anchor line fragment of its toolbar right cluster
CLUSTERS = {
 "glass-books": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-browser": "GlassGroup { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-calculator": "id: modeBtn",
 "glass-calendar": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-camera": "GlassGroup { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-clock": "Item { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-code": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-contacts": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-dictionary": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-disks": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-files": "Row { id: rightRow; anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-fonts": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-help": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-mail": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-maps": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-messages": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-monitor": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-notes": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-passwords": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-photos": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-podcasts": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-presentation": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-recorder": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-reminders": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-screenshot": "GlassGroup { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-spreadsheet": "anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-stickies": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-text": "Row { id: toolbarRight; anchors.right: parent.right",
 "glass-translate": "GlassGroup { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-weather": "Row { anchors.right: parent.right; anchors.rightMargin: 54",
 "glass-writer": "anchors.right: parent.right; anchors.rightMargin: 54",
}
for app, frag in CLUSTERS.items():
    qml = (root / f"apps/{app}/qml/Main.qml").read_text()
    i = qml.find(frag)
    check(i >= 0, f"{app}: toolbar cluster anchor missing ({frag!r})")
    if i >= 0:
        window = qml[i:i + 220]
        m = re.search(r"rightMargin:\s*(\d+)", window)
        check(m is not None and int(m.group(1)) >= 54,
              f"{app}: toolbar right cluster margin "
              f"{m.group(1) if m else 'none'} < 54 tile reserve")

win = (root / "apps/glass-ui/qml/GlassWindow.qml").read_text()
check("RESERVE CONTRACT" in win, "GlassWindow tile reserve contract documented")
check("id: tileButton" in win, "tile button still injected")
print("toolbar tile-reserve guards:", "FAIL" if fail else "ok")
sys.exit(fail)
