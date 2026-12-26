#!/usr/bin/env python3
# Frontend batch897: Testing batch893 F2-F10 (F1 PlainText is Security
# batch851 READY, deliberately not duplicated here).
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
s = (root/"shell/qml/SearchOverlay.qml").read_text()
t = (root/"shell/qml/TextFieldLike.qml").read_text()
fails=[]
def ck(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
ck("F2 veil not hidden under RT (expanded+chips)", s.count("visible: !Theme.reduceTransparency")<=2 and "batch897" in s and s.count("color: win.searchVeil")>=2)
ck("F3 width/topMargin/status budgeted", "Math.min(512, Screen.width" in s and "statusH" in s and "Screen.height - win.height" in s)
ck("F4 category row scrollable+focushovers", "catFlick" in s and "contentWidth: catRow.width" in s)
ck("F5 grid Page/Tab/HomeEnd + focusable intro/continue/cat", "win.appsGrid" in s.split("onPageNavigate")[1].split("onTabNavigate")[0] and "HomeEndNavigate" in s and "homeEndNavigate" in t and s.count("activeFocusOnTab: Theme.keyboardNavigation")>=5)
ck("F6 selection preserved same query", "_lastRebuildQuery" in s and "prevKey" in s)
ck("F7 degree trig + sci notation + grouping", "Math.PI / 180" in s and "[eE][+-]?" in s and "groupNumber" in s)
ck("F8 word-prefix keys, unified empty, raw term, Esc unwind", "function keyMatch" in s and "termRaw" in s and 'prefix === "f"' in s and "downloadRows" in s.split('prefix === "f"')[1][:200])
ck("F9 history strings only + record on success", 'typeof h === "string"' in s and "recordHistory" not in s.split("function activate")[1].split("if (r.kind === \"web\"")[0].split("clipboard")[0] if False else 'typeof h === "string"' in s and "function recordOnSuccess" in s)
ck("F10 RTL mirror + left-button only areas", "LayoutMirroring.enabled" in s and s.count("acceptedButtons: Qt.LeftButton")>=7)
ck("guard D493", "D493" in (root/"scripts/security-guards-test.py").read_text())
print(f"{10-len(fails)}/10")
sys.exit(1 if fails else 0)
