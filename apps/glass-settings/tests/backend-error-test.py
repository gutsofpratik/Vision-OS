#!/usr/bin/env python3
"""batch847: BackendError banner (Testing batch844 F1-F10)."""
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
s = (R/'apps/glass-settings/qml/BackendError.qml').read_text()
fails=[]
def chk(n,c):
    print(('PASS ' if c else 'FAIL ')+n)
    if not c: fails.append(n)
chk('F1 PlainText selectable TextEdit', 'TextEdit' in s and 'textFormat: TextEdit.PlainText' in s and 'readOnly: true' in s and 'selectByMouse: true' in s)
chk('F1 raw classes suppressed', all(x in s for x in ['org.freedesktop','command not found','polkit','permission denied','traceback','exit code']))
chk('F2 structured kind, no generic network headline key', 'property string kind' in s and 'm.indexOf("network")' not in s and 'root.kind === "wifi"' in s)
chk('F3 focusable + icon ignored + focus ring', 'activeFocusOnTab: root.visible' in s and 'Accessible.ignored: true' in s and 'activeFocus' in s)
chk('F4 cap + wrap anywhere', 'WrapAnywhere' in s or 'TextEdit.Wrap' in s and 'slice(0,' in s)
chk('F5 message not masked by messages', 'list.push(root.message)' in s)
chk('F6 timeout normalised + case-insensitive dedupe', 'taking too long' in s and 'toLowerCase()' in s and 'seen' in s)
chk('F8 RTL mirror + zero-width fallback + centred icon', 'LayoutMirroring' in s and 'parent.width > 0' in s and 'verticalCenter: parent.verticalCenter' in s)
chk('F9 solidGlass/contrast honoured', 'Theme.solidGlass' in s and 'Theme.increaseContrast' in s)
chk('F10 churn debounce + reduce-motion height', 'Timer' in s and 'Theme.reduceMotion' in s and 'Behavior on implicitHeight' in s)
print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
