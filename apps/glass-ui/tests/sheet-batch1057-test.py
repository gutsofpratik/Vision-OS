#!/usr/bin/env python3
"""batch1057 GlassSheet whole-surface (Testing batch1054 F1-F10)."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
fails, n = [], 0
def chk(name, cond):
    global n; n += 1
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)
def rd(p): return (R / p).read_text()
s = rd('apps/glass-ui/qml/GlassSheet.qml')
t = rd('apps/glass-ui/qml/Theme.qml')
chk('F1 backdrop all buttons+wheel', s.count('acceptedButtons: Qt.AllButtons') >= 2
    and s.count('onWheel: wheel => { wheel.accepted = true }') >= 2)
chk('F1 panel swallow area', 'id: panelSwallow' in s)
chk('F2 overlay stack z by open time', 'claimOverlayZ' in t and 'root.z = Theme.claimOverlayZ()' in s
    and 'z: 18000' not in s)
chk('F3 clipped/opacity focus skip + visual order', '_collectFocusable' in s
    and 'mapToItem(contentHolder' in s and 'opacity <= 0.05' in s)
chk('F4 AT fallback name+description+ignored on close',
    'Accessible.ignored: !root._shown' in s and 'Accessible.description' in s
    and 'accessibleName' in s and 'qsTr("Dialog")' in s)
chk('F5 glass material + solid gate', 'GlassPanel {' in s and 'Theme.sheetPanel' in s
    and 'sheetPanel:' in t and 'sheetBackdrop:' in t and 'solidGlass' in t.split('sheetPanel:')[1][:300])
chk('F6 one cancel path emits before restore', 'function cancel()' in s
    and s.index('root.cancelled()') < s.index('function _restoreFocus')
    and 'Keys.onEscapePressed' in s and 'root.cancel()' in s)
chk('F6 cleanup callers use cancel()',
    'onClicked: passwordSheet.cancel()' in rd('apps/glass-notes/qml/Main.qml')
    and 'personSheet.cancel()' in rd('apps/glass-photos/qml/Main.qml'))
chk('F7 default button Return, text field exempt', 'defaultButton' in s
    and '_resolvedDefault' in s and '_focusInTextField' in s
    and 'sequences: ["Return", "Enter"]' in s)
chk('F8 title PlainText RTL tooltip', 'textFormat: Text.PlainText' in s
    and 'Qt.RightToLeft' in s and 'sheetTitle.truncated' in s
    and 'GlassTooltip' in s)
chk('F9 effective visibility both ways', '_effectivelyVisible' in s
    and s.count('_effectivelyVisible(') >= 3)
chk('F10 backdrop/panel click defocuses', s.count('root.forceActiveFocus()') >= 3
    and 'onClicked: root.forceActiveFocus()' in s)
chk('fade content inert', 'contentHolder' in s and s.count('enabled: root._shown') >= 3)
print(f"{n-len(fails)}/{n}")
sys.exit(1 if fails else 0)
