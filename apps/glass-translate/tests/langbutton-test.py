#!/usr/bin/env python3
"""LangButton/LangPicker grammar (Testing batch779 F1-F8, frontend782).
Static harness: asserts the QML carries each fix; NOT a VM test."""
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
main = (root/"apps/glass-translate/qml/Main.qml").read_text()
pop = (root/"apps/glass-ui/qml/GlassPopover.qml").read_text()
fails=[]
def check(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
# F1 containment/return/one-picker/no-reset
check("F1 openPicker guards re-open reset", "if (picker.shown) return" in main)
check("F1 openPicker closes other picker", "closeOtherPicker" in main)
check("F1 popover returns focus to anchor", "anchorItem" in pop and "forceActiveFocus" in pop.split("function close")[1][:600])
check("F1 picked suppresses anchor return", "suppressFocusReturn" in main and "suppressFocusReturn" in pop)
check("F1 Tab contained search<->rows", "onTabPressed" in main and "onBacktabPressed" in main)
# F2 open state + click-through
check("F2 button open state bound", "open: fromPicker.shown" in main and "open: toPicker.shown" in main)
check("F2 chevron rotates open", "rotation: langBtn.open ? 180 : 0" in main)
check("F2 Accessible checked=open", "Accessible.checked: langBtn.open" in main)
check("F2 click-away handler forwards other pill/swap", "clickAwayHandler" in pop and "clickAwayHandler" in main)
# F3 detected/offline truth
check("F3 detected in pill label", 'qsTr("Detect language · %1")' in main)
check("F3 offline tag on pill", 'text: qsTr("Offline")' in main.split("component LangPicker")[0].split("component LangButton")[1])
# F4 press/repeat/arrows/typeahead
check("F4 pressed scale", "langBtnArea.pressed" in main)
check("F4 auto-repeat guard", "isAutoRepeat" in main.split("component LangPicker")[0].split("component LangButton")[1])
check("F4 Up opens + Left/Right move", "onUpPressed" in main and "prevFocus" in main and "nextFocus" in main)
check("F4 type-ahead opens with query", "initialQuery" in main)
# F5 detach/stale
check("F5 wheel closes popover", "onWheel" in pop)
check("F5 resize closes popover", "onWidthChanged" in pop and "onHeightChanged" in pop)
check("F5 pair change closes stale picker", "onFromLangChanged" in main and "onToLangChanged" in main)
check("F5 scroll closes picker", "onContentYChanged" in main)
# F6 AT identity
check("F6 name/description split", "Accessible.description" in main.split("component LangPicker")[0].split("component LangButton")[1])
check("F6 children ignored", main.split("component LangPicker")[0].split("component LangButton")[1].count("Accessible.ignored: true")>=2)
check("F6 empty sideLabel safe", 'sideLabel.length > 0' in main)
# F7 enabled/focus ring
check("F7 enabled gates tab/press/hover", "activeFocusOnTab: langBtn.enabled" in main and "hoverEnabled: langBtn.enabled" in main)
check("F7 focus ring tokens", "Theme.focusRingWidth" in main.split("component LangPicker")[0].split("component LangButton")[1] and "Theme.focusRingOffset" in main)
# F8 RTL
check("F8 RTL mirroring", "LayoutMirroring.enabled" in main.split("component LangPicker")[0].split("component LangButton")[1])
print(f"{len(fails)} FAIL" if fails else "ALL PASS")
sys.exit(1 if fails else 0)
