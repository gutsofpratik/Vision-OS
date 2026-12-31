#!/usr/bin/env python3
# batch962: Testing batch958 F1-F10 (Files whole surface) static guard.
import pathlib, sys
repo = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (repo/p).read_text()
main=read("apps/glass-files/qml/Main.qml"); side=read("apps/glass-files/qml/Sidebar.qml")
pane=read("apps/glass-files/qml/FilePane.qml"); col=read("apps/glass-files/qml/ColumnView.qml")
lst=read("apps/glass-files/qml/FileList.qml"); cell=read("apps/glass-files/qml/FileGridCell.qml")
icon=read("apps/glass-files/qml/IconView.qml"); gal=read("apps/glass-files/qml/GalleryView.qml")
grp=read("apps/glass-files/qml/GroupedGrid.qml"); info=read("apps/glass-files/qml/GetInfo.qml")
ficon=read("apps/glass-files/qml/FileIcon.qml"); cpp=read("apps/glass-files/src/filesmodel.cpp")
checks=[
 ("F1 no Tab pane hijack, F6 gated", 'sequence: "Tab"' not in main and 'sequence: "F6"' in main and "win.dualPane && win.fileKeysLive" in main),
 ("F1 DropRow focus+keys+ring", "dropRow.activeFocus" in side and "dropRow.activate()" in side.split("id: dropRow",1)[1].split("Keys.onSpacePressed:",1)[1][:190] and "if (dropRow._usable) dropRow.clicked()" in side),
 ("F1 tab cells focusable", "tabCell.activeFocus" in main and "activeFocusOnTab: true" in main),
 ("F2 ctrl shortcuts gated on text/sheet", "fileKeysLive: !win.textEditing && !win.sheetOpen" in main and "textEditing: searchField.inputFocus" in main and main.count("enabled: win.fileKeysLive")>=10),
 ("F3 sheet accept via guarded confirm", "function confirm()" in main and "if (primaryEnabled)" in main and main.count("Btn.confirm()") >= 8 and "onAccepted:" in main and not any(".confirmed()" in line for line in main.splitlines() if "onAccepted:" in line)),
 ("F4 columns context+background+middle signals", "signal contextRequested" in col and "signal backgroundContext" in col and "onContextRequested" in pane),
 ("F4 columns selection drives verbs/QL", "selectedCount > 0" in main and "selectedPaths()" in main and "renamePath" in cpp and "duplicatePath" in cpp),
 ("F4 rename F2 not Return", 'shortcut: "F2"' in main and 'sequence: "F2"' in main),
 ("F5 shift-extend/home/end/page/typeahead/menu", all(s in main for s in ['"Shift+Down"','"Home"','"End"','"PgDown"','"Menu"',"typeAhead"])),
 ("F5 rows/cells focus+rich AT", "rowBg.activeFocus" in lst and "cell.activeFocus" in cell and "selectedRows.length" in lst),
 ("F5 middle-click new tab", "MiddleButton" in lst and "MiddleButton" in cell and "openInNewTab" in main),
 ("F6 tabs shrink/scroll/middle/right/drag", "tabFlick" in main and "closeOtherTabs" in main and "moveTab" in main),
 ("F6 single-tab Ctrl+W closes window", "win.tabs.length > 1 ? win.closeTab(win.activeTab) : win.close()" in main),
 ("F7 inspector overlay+toggle+honest label", "Hide Inspector" in main and "win.inspectorOn = !win.inspectorOn" in main and 'viewMode !== "columns"' not in main),
 ("F7 multi-select inspector summary", "selectionCount" in info and "items selected" in info),
 ("F8 empty states", "This folder is empty" in pane and "Trash is empty" in pane),
 ("F8 grouped cap notice", "groupingCapped" in grp and "headers are hidden" in grp),
 ("F8 search scope in pill", "and subfolders" in main and "Search " in main),
 ("F8 banners AT alert", "Accessible.AlertMessage" in main),
 ("F9 QL stepping+return+selectable text", "function step(" in main and "TextEdit" in main and "readOnly: true" in main),
 ("F9 banners stacked+dismissible", "dismissError" in main and 'win.errorText.length === 0' not in main.split("noticeText.length")[1][:80]),
 ("F10 RTL mirroring", "LayoutMirroring.enabled" in main and "childrenInherit: true" in main),
 ("F10 accentText sidebar", "Theme.accent :" not in side and side.count("Theme.accentText")>=4),
 ("F10 search pill glass token no shadow slab", "Qt.rgba(1, 1, 1, 0.92)" not in main and "toolbarShadow" not in main),
 ("F10 zebra token", "Qt.rgba(1, 1, 1, 0.045)" not in lst and "Theme.grouped" in lst),
 ("F10 fileicon band ink darkened", '"#f2994a"' not in ficon and '"#8e8e93"' not in ficon),
 ("batch962 marker", "batch962" in main),
]
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
