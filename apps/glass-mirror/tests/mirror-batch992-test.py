#!/usr/bin/env python3
"""batch992: Testing batch989 F1-F10 Mirror fixes (structural)."""
import os, sys
ROOT=os.path.join(os.path.dirname(__file__),"..","..","..")
def read(p):
    with open(os.path.join(ROOT,p)) as f: return f.read()
fails=[]; n=0
def check(name,cond):
    global n; n+=1
    if not cond: fails.append(name)
qml=read("apps/glass-mirror/qml/Main.qml")
cpp=read("apps/glass-mirror/src/backend.cpp")
hdr=read("apps/glass-mirror/src/backend.h")
# F1 keyboard/AT/focus
# Row handles keys in one Keys.onPressed (arm/fire on release,
# auto-repeat/Esc grammar), not per-key handlers.
check("F1 Enter+arrows+focus ring+AT press", all(s in qml for s in ["Keys.onPressed","Qt.Key_Enter","Qt.Key_Up","Qt.Key_Down","Accessible.onPressAction","activeFocus","Theme.focusRing"]))
# F2 context/double/drop
check("F2 context menu double drop", all(s in qml for s in ["GlassContextMenu","RightButton","onDoubleClicked","DropArea","onDropped"]))
# F3 confirm + busy disable
check("F3 unpair confirm + busy", "GlassAlert" in qml and "unpairAlert" in qml and "Mirror.busy" in qml and "m_busy" in cpp)
# F4 no silent retarget: explicit selection only, paired-first order backend
check("F4 no silent fallback", "return Mirror.devices.length" not in qml and "selectionNote" in qml and "_autoSelected" in qml)
check("F4 paired-first sort", "pairedFirst" in cpp)
# F5 menu state + edit/shortcuts/return send
check("F5 menu gates + shortcuts + accepted", all(s in qml for s in ["win.canRing","win.canSendFile",'sequence: "Ctrl+R"','sequence: "Ctrl+W"',"onAccepted: win.sendTextNow()"]) and '"Edit"' in qml)
# F6 keep text until success, share gate
check("F6 text kept on failure", "onSendTextFinished" in qml and "sendTextFinished" in hdr and "pendingSendText" in qml)
check("F6 share gate send text", "win.device.share" in qml)
# F7 mirror selected paired reachable + early-exit honesty
check("F7 mirror gate+monitor", "win.canMirror" in qml and "m_mirrorProc" in cpp and "Q_UNUSED(id)" not in cpp and "Starting mirroring" in cpp)
# F8 share toggle + plugin busy guard
check("F8 share toggle", '"share"' in qml and "File sharing" in qml and "m_pluginBusy" in cpp)
# F9 scrollbars, ensure visible, banner expiry, poll, stale error clear
check("F9 scrollbars+ensure+expiry", qml.count("GlassScrollBar")>=2 and "ensureVisible" in qml and "bannerTimer" in qml)
check("F9 poll+stale clear", "m_pollTimer" in cpp and "m_error.clear()" in cpp)
# F10 hero elide, plural header, mirror section hidden no device, no dup battery hero
check("F10 hero elide+plural+hidden", "MY PHONES" in qml and "elide: Text.ElideRight" in qml and "visible: win.device !== null" in qml)
print(f"mirror-batch992: {n-len(fails)}/{n}")
for f in fails: print("FAIL",f)
sys.exit(1 if fails else 0)
