#!/usr/bin/env python3
# batch952: Testing batch948 F1-F10 static contract (harness, not VM).
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root/"apps/glass-photos/qml/Main.qml").read_text()
h = (root/"apps/glass-photos/src/backend.h").read_text()
cpp = (root/"apps/glass-photos/src/backend.cpp").read_text()
checks = [
 ("F1 cancel clears merge", "onCancelled: win.clearMerge()" in q),
 ("F1 non-merge trash clears merge", "function askTrash(" in q and "win.clearMerge()" in q),
 ("F2 live preview overlay", "adjPreview" in q and "win.adjBright" in q),
 ("F2 dirty guard", "adjDirty" in q and "discardAdjDialog" in q),
 ("F3 slideshow pauses modal", "win.slideshow && !win.modalOpen" in q),
 ("F3 slideshow stops at end", "function slideshowStep()" in q),
 ("F4 row arrows", "function moveSelectionRow(" in q and '"Up"' in q and '"Down"' in q),
 ("F4 roving tile tab", "activeFocusOnTab: tile.modelData.item.path === win.selected" in q),
 ("F4 roving thumb tab", "activeFocusOnTab: thumb.modelData.path === win.current" in q),
 ("F5 Ctrl+F", '"Ctrl+F"' in q),
 ("F5 plain Delete", 'sequence: "Delete"' in q),
 ("F5 guarded Ctrl+I/R", q.count("!win.modalOpen") >= 3),
 ("F6 search folder/date", "items[i].folder" in q and "capturedEpoch" in q.split("function visibleItems()")[1].split("function visiblePaths")[0]),
 ("F6 query cleared on section", 'win.query = ""; searchPill.text = ""' in q),
 ("F6 search in viewer", "visible: !win.current" not in q.split("SearchPill { id: searchPill")[1].split("}")[0]),
 ("F7 viewer menu", "stageMenuArea" in q or "onTapped: (eventPoint, button)" in q),
 ("F7 album rename/delete backend", "renameAlbum" in h and "deleteAlbum" in h and "renameAlbum" in cpp),
 ("F7 album menu", "albumMenu" in q),
 ("F7 middle favourite", "Qt.MiddleButton" in q),
 ("F8 seg focus", "segCell.activeFocus" in q),
 ("F8 wheel accumulate", "mapWheelAccum" in q),
 ("F8 left-only pan", "acceptedButtons: Qt.LeftButton" in q),
 ("F8 popup Esc", "Keys.onEscapePressed: win.mapPopup = null" in q),
 ("F9 pin accentInk", "color: Theme.accentInk" in q),
 ("F9 no grey gradient pins", "#8e8e93" not in q),
 ("F9 no hardcoded map navy", "#17384a" not in q and "#0c0c10" not in q),
 ("F10 mirroring", "LayoutMirroring.enabled" in q),
 ("F10 locale label", "toLocaleDateString" in q),
 ("F10 size units", "function formatSizeKb(" in q),
 ("F10 natural sort", "numeric: true" in q),
 # Dec 30: SideRow must declare the signal album rows handle,
 # or the whole window fails to load (onContextRequested).
 ("SideRow contextRequested signal",
  q.count("signal contextRequested(real x, real y)") >= 2
  and "onContextRequested:" in q),
]
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
