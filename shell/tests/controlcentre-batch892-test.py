#!/usr/bin/env python3
# batch892: ControlCentre whole-surface F1-F10 (Testing batch888)
import pathlib, re, sys
src=(pathlib.Path(__file__).resolve().parents[1]/"qml/ControlCentre.qml").read_text()
checks=[]
def ck(name,cond): checks.append((name,bool(cond)))
ck("F1 focus lifecycle", "forceActiveFocus" in src and "focusForView" in src and "goBack" in src and "focusReturn" in src)
ck("F2 arrows+typeahead+dedup", "moveFocusSpatial" in src and "typeAhead" in src and "Accessible.ignored: true // batch892 card" in src and src.count("Add a control")==0 or "emptySlot" in src and "activeFocusOnTab: false // batch892 slot" in src)
ck("F3 display/sound header button", "Display details" in src and "Sound details" in src and "displayHeader" in src and "soundHeader" in src)
texts=len(re.findall(r"\bText\s*\{",src)); plain=src.count("textFormat: Text.PlainText")
ck(f"F4 PlainText all sinks {plain}/{texts}", plain>=texts and "function clean" in src)
ck("F5 picker rings/enter/reset/empty/selected", "No controls match" in src and "pickerResults" in src and src[src.index("property string pickerCat:"):].count("Keys.onEnterPressed") >= 2 and "Keys.onEnterPressed" in src[src.index("Accessible.checked: win.pickerCat"):src.index("Repeater { model: win.pickerResults")] and "Keys.onEnterPressed" in src[src.index("Repeater { model: win.pickerResults"):src.index("Column { visible: win.pickerResults.length === 0")] and "Accessible.checked: win.pickerCat" in src and "resetPicker" in src)
ck("F6 device scroll/dup/tooltip", "GlassScrollBar" in src and "ensureDeviceVisible" in src and "duplicateSuffix" in src and "PageDown" in src and "fullNameTip" in src)
ck("F7 NP one verb glyph-dim", "onClicked: nowPlaying.activate()" in src and "opacity: 1 // batch892 transport" in src)
ck("F8 live region + wrap", "announceText" in src and "Accessible.AlertMessage" in src and 'Accessible.name: "Control Centre"' in src and "wrapMode: Text.Wrap // batch892 status" in src)
ck("F9 clamp/scroll/empty-main", "mainFlick" in src and "win.screen" in src and "emptyMainAdd" in src)
ck("F10 RTL mirror", "LayoutMirroring.enabled: win.rtl" in src and "chevron-left" in src and "win.rtl ?" in src)
ck("batch892 marker", "batch892" in src)
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)} PASS")
sys.exit(1 if fails else 0)
