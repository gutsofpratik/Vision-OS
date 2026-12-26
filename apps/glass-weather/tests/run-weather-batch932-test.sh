#!/bin/sh
# batch932: Testing batch928 F1-F10 structural checks (harness, NOT VM proof)
set -u
cd "$(dirname "$0")/../../.." || exit 1
python3 - <<'PY'
import pathlib,sys
t=pathlib.Path("apps/glass-weather/qml/Main.qml").read_text()
checks=[
 ("F1 roving detail grid + ensure-visible + scrollbars", all(s in t for s in ["detailFocusPos","focusDetail","ensureVisible","GlassScrollBar","Keys.onRightPressed"])),
 ("F2 card chrome focus shows all buttons", "chromeFocus" in t and t.count("placeCard.chromeFocus")>=3),
 ("F3 popover modal focus trap restore scroll AT", all(s in t for s in ["popInvoker","closeDetail","popClose.forceActiveFocus","Accessible.role: Accessible.Dialog","id: popFlick"])),
 ("F4 search highlight arrows gated raw-add clickaway esc-keeps", all(s in t for s in ["searchHighlight","Keys.onDownPressed","!Weather.searching","anchors.leftMargin: win.sidebarOpen ? Theme.sidebarWidth : 0"]) and 'sideSearchField.text = ""\n                              win.searchOpen = false' not in t),
 ("F5 AT hero error alert copy", all(s in t for s in ["heroSummary","Accessible.AlertMessage"]) and t.count("Accessible.AlertMessage")>=3),
 ("F6 context menus drag map wheel", all(s in t for s in ["placeMenu","heroMenu","acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton","Weather.movePlace(placeCard.index","onWheel"])),
 ("F7 menu checked enabled edit-note note shown", all(s in t for s in ["checked: !Weather.fahrenheit","checked: Weather.windUnit","Edit Note","win.place.note"])),
 ("F8 RTL mirroring locale time", "LayoutMirroring.enabled" in t and "toLocaleTimeString" in t),
 ("F9 glass tokens sidebar panels popover", all(s in t for s in ["Theme.sidebarGlass","panelGlass"]) and "Qt.rgba(0.04, 0.20, 0.30, 0.94)" not in t),
 ("F10 copy pill conditional uncapped alert field caps", "anchors.horizontalCenterOffset: win.sidebarOpen" in t and "maximumLineCount: alertRow.expanded ? 40" not in t and t.count("maximumLength:")>=2),
]
bad=0
for n,ok in checks:
    print(("ok  " if ok else "FAIL"),n); bad+=0 if ok else 1
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
PY
