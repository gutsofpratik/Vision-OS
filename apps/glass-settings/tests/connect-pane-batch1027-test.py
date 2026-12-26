#!/usr/bin/env python3
"""Batch1027: Team1ConnectPane Testing batch1024 F1-F10 (static).

No NetworkManager/BlueZ in CI; checks the QML contract that keeps
identity, markup, keyboard, refresh and layout honest.
"""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
Q = (ROOT/"apps/glass-settings/qml/Team1ConnectPane.qml").read_text()
BTN = (ROOT/"apps/glass-ui/qml/GlassButton.qml").read_text()
SHEET = (ROOT/"apps/glass-ui/qml/GlassSheet.qml").read_text()
DLG = (ROOT/"apps/glass-ui/qml/GlassDialog.qml").read_text()
ERR = (ROOT/"apps/glass-settings/qml/BackendError.qml").read_text()
fails=[]
def check(n,cond,msg):
    print(("PASS " if cond else "FAIL ")+n+" "+msg)
    if not cond: fails.append(n)
# F1 Details only on joined network
seg1=Q[Q.index('label: qsTr("Details…")')-200:Q.index('"wifi-details")')]
check("F1", 'visible: net.modelData.inUse' in seg1, "Details gated to inUse")
# F2 selected interface identity vs primary device, gate + banner + disable
check("F2", all(s in Q for s in ["selectedIface","ifaceIsPrimary",'mapVal(Backend.networkInfo, "device")',"root.selectedIface = iface.modelData.name"]) and Q.count("!root.ifaceIsPrimary")>=3, "iface identity gate/banner/disable")
# F3 PlainText on every Text in pane + shared title/label/error surfaces
def plain(s): return s.count("Text {")>0 and s.count("textFormat: Text.PlainText")>=s.count("Text {")
check("F3", all(plain(s) for s in [Q,BTN,SHEET,DLG,ERR]), f"PlainText counts Q={Q.count('textFormat: Text.PlainText')}/{Q.count('Text {')}")
# F4 arrows open menu, never commit
check("F4", "Keys.onDownPressed: pk.openMenu()" in Q and "Keys.onUpPressed: pk.openMenu()" in Q and "indexOf(pk.value) + 1" not in Q, "picker arrows open menu")
# F5 trailing refresh
check("F5", "refreshTrailing" in Q and "refreshTrailing.restart()" in Q and "onTriggered: root.refreshReal()" in Q, "trailing refresh scheduled")
# F6 context leak
check("F6", Q.count('root.pane === "Energy" && root.sub.length === 0')>=2 and Q.count('(root.pane === "VPN" && root.sub.length === 0)')>=2, "Energy/VPN loaders sub-gated")
# F7 join sheet settle
seg=Q[Q.index("GlassSheet { id: joinSheet"):]
check("F7", all(s in seg for s in ["joinPending","!root.joinSecured || joinPw.text.length > 0","onWifiChanged","joinPw.forceActiveFocus()"]) and "joinPw.text = \"\"; joinSheet.close()" not in seg.split("onConfirmed")[0].split("joinConfirm")[1], "join stays open until settle, empty-secured disabled, autofocus")
# F8 join-other flexible + Return + AT names
seg8=Q[Q.index('root.sub === "join-other"'):Q.index("Live Bluetooth")]
check("F8", "Flow {" in seg8 and "width: 240" not in seg8 and "width: 200" not in seg8 and seg8.count("onAccepted:")>=2 and seg8.count("Accessible.name:")>=2, "join-other wraps, Return joins, fields named")
# F9 accessible names include identity
check("F9", "property string accessibleName" in BTN and "Accessible.name: root.accessibleName" in BTN and Q.count("accessibleName:")>=9, f"button accessibleName x{Q.count('accessibleName:')}")
# F10 editors below sections, flexible notes
check("F10", Q.index('visible: root.sub === "dns"')>Q.index("Repeater { model: root.sections") and Q.index('visible: root.sub === "proxy"')>Q.index("Repeater { model: root.sections") and "width: 340" not in Q[Q.index('visible: root.sub === "dns"'):Q.index("VPN create/import")] and "width: 360" not in Q, "dns/proxy below sections, notes flexible")
print(f"\n{10-len(fails)}/10 pass" + (f"; failures {fails}" if fails else ""))
sys.exit(1 if fails else 0)
