#!/usr/bin/env python3
"""ColumnView batch764 F1-F10 static harness (NOT VM)."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
cv = (root/"apps/glass-files/qml/ColumnView.qml").read_text()
fp = (root/"apps/glass-files/qml/FilePane.qml").read_text()
cpp = (root/"apps/glass-files/src/filesmodel.cpp").read_text()
tip = (root/"apps/glass-ui/qml/GlassTooltip.qml").read_text()
fails=[]; n=0
def check(name, cond):
    global n; n+=1
    if not cond: fails.append(name)
# F1 markup
check("F1 PlainText >=6 in ColumnView", cv.count("textFormat: Text.PlainText")>=6)
check("F1 tooltip PlainText", "textFormat: Text.PlainText" in tip)
# F2 context
check("F2 signals", "signal contextRequested(int row, real x, real y)" in cv and "signal backgroundContext(real x, real y)" in cv)
check("F2 row right button", "acceptedButtons: Qt.LeftButton | Qt.RightButton" in cv)
check("F2 FilePane wiring", "columnView" in fp and fp.count("onContextRequested")>=4 and fp.count("onBackgroundContext")>=4)
check("F2 background clear", "function clearSelection" in cv)
# F3 pending collapse / double
check("F3 pendingCollapse", "pendingCollapse" in cv and "pendingToggle" in cv)
check("F3 double guard", "mouse.button !== Qt.LeftButton" in cv and "openSelection" in cv)
# F4 selection truth
check("F4 cmd-shift union", "cmd && shift" in cv or "shift && cmd" in cv)
check("F4 toggle-off clears selections", 'selections = selections.slice(0, colIndex).concat([""])' in cv)
check("F4 ancestor grey", "ancestor" in cv.lower() and "Theme.sidebarSelection" in cv)
check("F4 selectAll anchor+truncate", "function selectAll" in cv and "anchorIndex =" in cv.split("function selectAll")[1].split("function ")[0])
# F5 keyboard
for k in ["Key_Home","Key_End","Key_PageUp","Key_PageDown","Key_Escape","typeAhead"]:
    check("F5 "+k, k in cv)
check("F5 moveColumn no truncate", "function moveColumn" in cv and "columns = columns.slice" not in cv.split("function moveColumn")[1].split("function revealSelection")[0])
check("F5 up-no-selection last", "dir < 0 ? list.length - 1 : 0" in cv)
# F6 refresh/prune/sort
check("F6 sort/hidden connections", "onSortChanged" in cv and "onShowHiddenChanged" in cv)
check("F6 prune", "function refreshAndPrune" in cv)
check("F6 entriesFor sort key", "m_sortKey" in cpp.split("FilesModel::entriesFor")[1].split("QString FilesModel::uniqueName")[0])
# F7 geometry/bars/cache
check("F7 real widths 220/260", "col * 220" in cv and "240" not in cv.split("function revealSelection")[1].split("property bool dragForceCopy")[0])
check("F7 scroll only if offscreen", "contentX + width >= contentWidth" in cv)
check("F7 scrollbars", cv.count("GlassScrollBar")>=2 and "hThumb" in cv)
check("F7 preserve contentY + cache", "savedY" in cv and "entriesCache" in cv)
# F8 drop
check("F8 probe-before-count", "dropAccepted" in cv and cv.index("dropHandler(\"probe\"") < cv.rindex("folderDropHover++") if "folderDropHover++" in cv else False)
check("F8 column drop label", "dropLabel" in cv or "columnDropLabel" in cv)
check("F8 dragging destruction reset", "Component.onDestruction" in cv and "root.dragging = false" in cv)
check("F8 mime cache + live alt", "dragMimeCache" in cv and "onPositionChanged" in cv)
# F9 preview/tag
check("F9 x-only removal", "anchors.right: parent.right" in cv and "width: 24" in cv.split("id: chipArea")[1].split("}")[0] if "id: chipArea" in cv else False)
check("F9 focus ring 2", "border.width: chip.activeFocus ? 2 : 1" in cv)
check("F9 reveal field/open", "revealPreviewItem" in cv and cv.count("revealPreviewItem")>=4)
check("F9 archive image guard", "isArchiveEntryPath(root.previewPath)" in cv.split("id: previewImg")[1].split("FileIcon")[0] if "id: previewImg" in cv else False)
check("F9 tooltip+kind", "GlassTooltip" in cv and "preview.kind" in cv)
# F10 AT/RTL/empty
check("F10 row focusable+description+menu", "activeFocusOnTab: true" in cv and "Accessible.description" in cv and "onShowMenuAction" in cv)
check("F10 list label", "Accessible.role: Accessible.List" in cv)
check("F10 RTL mirroring", "LayoutMirroring.enabled" in cv)
check("F10 no-matches wording", "No matches" in cv)
print(f"{n-len(fails)}/{n} PASS" + ("" if not fails else " FAIL: "+", ".join(fails)))
sys.exit(1 if fails else 0)
