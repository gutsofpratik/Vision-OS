#!/usr/bin/env python3
# batch972: Testing batch969 F1-F10 static checks on Text Main.qml.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root/"apps/glass-text/qml/Main.qml").read_text()
fails=[]
def check(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
def fn(name):
    m=re.search(r"function "+name+r"\b.*?(?=\n    function |\n    property |\n    Timer |\n    Shortcut |\Z)", q, re.S)
    return m.group(0) if m else ""
# F1 arms expire
check("F1 disarmClose clears both arms", "function disarmClose()" in q and "win.closeArmed = false" in fn("disarmClose") and "win.pendingClose = -1" in fn("disarmClose"))
check("F1 edit/undo disarms via refreshDirty", "win.disarmClose()" in fn("refreshDirty"))
check("F1 save disarms", "win.disarmClose()" in fn("saveCurrent"))
check("F1 convert disarms", "win.disarmClose()" in fn("convertFormat"))
# F2/F3/F4
oc=fn("openCurrent"); check("F2 dirty-gated typed open", "pendingOpenPath" in oc and "unsaved changes" in oc and oc.index("pendingOpenPath") < oc.index("Doc.loadFile"))
sc=fn("saveCurrent"); check("F3 other-tab guard in saveCurrent", "is open in another tab" in sc and sc.index("is open in another tab") < sc.index("Doc.saveFile"))
check("F3 replace-confirm arm", "saveArmPath" in sc and "save again to replace" in sc and sc.index("saveArmPath") < sc.index("Doc.saveFile"))
check("F3 dialog route pre-arms (already confirmed)", "win.saveArmPath = path" in fn("saveAsUrl"))
st=fn("stash"); check("F4 stash never adopts typed path", "pathField" not in st)
check("F4 diff uses doc.path", "Doc.diffAgainstDisk(win.doc.path" in q)
check("F4 convert registers doc.path", "Doc.setFileFormat(win.doc.path" in fn("convertFormat"))
# F5
up=fn("untitledPath"); check("F5 untitled candidate loop taken-check", "while" in up and "Doc.samePath" in up and "docs.length + 1" not in up)
# F6
check("F6 sheetOpen covers sheets", all(s+".shown" in q for s in ["printSheet","prefsSheet","statsSheet","spellSheet","diffSheet","extractSheet"]))
check("F6 fieldFocused covers fields", all(s+".activeFocus" in q for s in ["findField","replaceField","pathField","gotoField"]))
shortcuts=re.findall(r"Shortcut \{[^}]*\}", q, re.S)
gated=[s for s in shortcuts if "docShortcutsEnabled" in s]
check("F6 most shortcuts gated (%d/%d)"%(len(gated),len(shortcuts)), len(shortcuts)>=30 and len(gated)>=len(shortcuts)-4)
for seq in ['"Ctrl+Z"','"Ctrl+W"','"Ctrl+S"','"F2"','"Alt+Up"','"Ctrl++"']:
    check("F6 gated "+seq, any(seq in s and "docShortcutsEnabled" in s for s in shortcuts))
# F7
check("F7 tab/path row always visible", "visible: win.docs.length > 1" not in q)
check("F7 no layout jump height", "(win.docs.length > 1 ? 32 : 0)" not in q)
# F8
fx=q[q.index('label: qsTr("Close find")'):q.index('label: qsTr("Close find")')+220]
check("F8 find X refocuses editor", "findOpen = false" in fx and "editor.forceActiveFocus()" in fx)
cf=[s for s in shortcuts if '"Ctrl+F"' in s][0]
check("F8 Ctrl+F refocus+select when open-unfocused", "findField.activeFocus" in cf and "findField.selectAll()" in cf)
# F9
pr=q[q.index("model: win.printQueues"):q.index("GlassSheet { id: prefsSheet")]
check("F9 print row focus/keys/AT", "activeFocusOnTab: true" in pr and "Keys.onSpacePressed" in pr and "Accessible.role" in pr and "Accessible.onPressAction" in pr)
check("F9 print description elides before Default", "elide: Text.ElideRight" in pr and "anchors.right: defaultLabel.left" in pr)
# F10
check("F10 ruler glass token not hardcoded", '"#2c2c2e"' not in q and '"#f6f6f6"' not in q and re.search(r"id: ruler.*?color: Theme\.capsule", q, re.S) is not None)
pv=q[q.index("id: previewText")-600:q.index("id: previewText")+900]
check("F10 preview scrollbar+keyboard", "GlassScrollBar" in q[q.index("previewOpen"):q.index("Row { x: 12; width: parent.width - 24; height: 20")] and "Keys.onPageDownPressed" in q)
check("F10 preview selectable read-only", "TextEdit { id: previewText" in q and "readOnly: true" in pv and "selectByMouse: true" in pv)
print(f"{len(fails)} failure(s)" if fails else "ALL PASS")
sys.exit(1 if fails else 0)
