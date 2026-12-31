#!/usr/bin/env python3
# batch762 FileList (Testing batch759 F1-F10) static audit.
# Harness only: no QtQuick runtime proof, NOT VM.
import pathlib, re, sys
repo = pathlib.Path(__file__).resolve().parents[3]
q = (repo/"apps/glass-files/qml/FileList.qml").read_text()
cpp = (repo/"apps/glass-files/src/filesmodel.cpp").read_text()
hdr = (repo/"apps/glass-files/src/filesmodel.h").read_text()
fails=[]
def chk(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
# F1 every dynamic Text PlainText: count Text blocks with user text
chk("F1 PlainText on >=7 dynamic Texts", q.count("textFormat: Text.PlainText")>=7)
chk("F1 no-matches PlainText+elide+width", "No matches" in q and "elide: Text.ElideRight" in q.split("No matches")[0][-400:])
# F2
chk("F2 double-click left/modifier guard", "mouse.button !== Qt.LeftButton" in q and "openSelection" in q)
chk("F2 open captures paths first", "model.openPath(paths[i])" in q)
# F3
chk("F3 pendingCollapse", "pendingCollapse" in q)
chk("F3 Ctrl+Shift union range", "union" in q.lower() or "indexOf(i) < 0) rows.push(i)" in q)
chk("F3 background left+marquee+header strip", "marquee" in q and "bgPress" in q and "groupHeaderArea" in q)
# F4
chk("F4 applySort batched invokable", "Q_INVOKABLE void applySort" in hdr and "FilesModel::applySort" in cpp)
chk("F4 sort resorts in place not reload", "resortInPlace();" in cpp.split("FilesModel::applySort")[1][:600] if "FilesModel::applySort" in cpp else False)
chk("F4 recents sort inert", "sortEnabled" in q and 'specialMode !== "recents"' in q)
chk("F4 header press activates pane", q.count("paneActivated()")>=3)
# F5
chk("F5 active selection accent", "root.paneActive ? Theme.selection" in q)
# F6
chk("F6 drop paint only accepted", "dropAccepted" in q and "folderDrop.containsDrag && folderDrop.dropAccepted" in q)
chk("F6 rejected endHover", "else { drag.accepted = false; endHover() }" in q)
# F7
chk("F7 focus release on hide + autorepeat + click focus", "onVisibleChanged" in q and "isAutoRepeat" in q and "forceActiveFocus()" in q)
chk("F7 chevron beside sorted label, dead/far chevrons gone", q.count("chevron-down")==1 and "visible: false // single indicator" not in q)
chk("F7 header wheel forwards", "onWheel" in q)
# F8
chk("F8 row focusable+ring+AT open/context", "Accessible.focusable: true" in q and "onOpenAction" not in q and "Accessible.onPressAction: root.openSelection" in q)
description = q.split("Accessible.description: row.kind", 1)[1].split("Accessible.selected:", 1)[0]
chk("F8 description size/date, list role/count, group heading",
    all(token in description for token in ("row.size", "row.added"))
    and "Accessible.List" in q and "root.model.count" in q and "Accessible.Heading" in q)
# F9
chk("F9 edge autoscroll + dragging reset + mime once", "edgeScroll" in q and "root.dragging = false" in q and "dragMimeCache" in q)
chk("F9 mimeData not recomputed per delegate", "Drag.mimeData: root.dragMime(row.index)" not in q)
# F10
chk("F10 RTL mirroring + IC zebra + aligned headers + tooltip", "LayoutMirroring.enabled" in q and "increaseContrast" in q and "GlassTooltip" in q and "colX" in q)
print(f"{len(fails)} failure(s)" if fails else "ALL PASS")
sys.exit(1 if fails else 0)
