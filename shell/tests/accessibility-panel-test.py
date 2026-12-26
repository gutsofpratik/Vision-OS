#!/usr/bin/env python3
# batch862: Testing batch859 F1-F10 static regression checks.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
p = (root/"shell/qml/AccessibilityPanel.qml").read_text()
pill = (root/"shell/qml/PillButton.qml").read_text()
fails=[]
def ck(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
ck("F1 scan identity not bare index", "scanTarget" in p and "targets.indexOf(win.scanTarget)" in p)
ck("F1 reset+highlight first on open", "win.resetScan()" in p)
ck("F1 pause on manual focus", "scanPaused" in p and "onActiveFocusItemChanged" in p)
ck("F2 voice-off stops recording", "stopRecordingIfNeeded" in p)
ck("F2 stop row visible while recording", 'System.dictationState === "recording"' in p and "listenRow" in p)
ck("F3 tap click-away empty glass all buttons", "TapHandler" in p and "Qt.RightButton" in p and "Qt.MiddleButton" in p)
ck("F4 keyboard landing first control", "focusFirstControl" in p)
ck("F4 arrows move focus", "moveFocus(1)" in p and "moveFocus(-1)" in p)
ck("F5 field escape connected", "onEscapePressed:" in p)
ck("F6 speak disabled empty/busy", "speakPill" in p and "enabled: field.text.trim() !== \"\"" in p and "speaking" in p)
ck("F6 field cleared on close", 'field.text = ""' in p)
ck("F6 pill enabled support", "property bool enabled: true" in pill)
ck("F7 alert role status", p.count("Accessible.AlertMessage")>=2)
ck("F7 empty dictation ignored", "Accessible.ignored: System.dictationStatus" in p)
ck("F7 danger ink panel token", "panelDanger" in p)
# contrast of chosen danger inks on white / black
def lum(hexs):
    c=[int(hexs[i:i+2],16)/255 for i in (1,3,5)]
    c=[x/12.92 if x<=0.03928 else ((x+0.055)/1.055)**2.4 for x in c]
    return 0.2126*c[0]+0.7152*c[1]+0.0722*c[2]
def ratio(a,b):
    la,lb=lum(a),lum(b); return (max(la,lb)+0.05)/(min(la,lb)+0.05)
m=re.findall(r'panelDanger: Theme\.light \? "(#[0-9a-f]+)" : "(#[0-9a-f]+)"', p)
ck("F7 danger contrast >=4.5 light-on-white dark-on-black",
   bool(m) and ratio(m[0][0],"#ffffff")>=4.5 and ratio(m[0][1],"#000000")>=4.5)
ck("F8 width capped by screen", "Math.min(356, Screen.width" in p)
ck("F8 height floor capped", "Math.min(Screen.height" in p)
ck("F8 qsTr strings", p.count("qsTr(")>=15)
ck("F8 RTL mirroring", "LayoutMirroring.enabled" in p)
ck("F9 halo off RT/IC", "Theme.reduceTransparency" in p and "panelTextStyle" in p)
ck("F9 header icon ignored", bool(re.search(r'GlassIcon \{ name: "accessibility"[^}]*Accessible\.ignored: true', p, re.S)))
ck("F9 voice mic glyph distinct", 'icon: "mic"' in p)
ck("F9 scan gated reduceFlashing", "Theme.reduceFlashing ? 3200 : 1600" in p)
ck("F10 settings launch checked before close", bool(re.search(r'if \(Apps\.launchExec.*?closePanel', p, re.S)))
ck("F10 help when no shortcuts even type-to-speak", "visible: !win.anyShortcut && !win.typeToSpeak" not in p and "visible: !win.anyShortcut" in p)
ck("F10 refresh coalesced", "scheduleRefresh" in p)
ck("F10 wheel over field not paging", "WheelHandler" in p)
print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
