#!/usr/bin/env python3
# batch957: Testing batch953 F1-F10 Music whole-surface fixes.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root/"apps/glass-music/qml/Main.qml").read_text()
checks = [
 ("F1 genres row", 'label: qsTr("Genres")' in q and 'win.setView("genres")' in q),
 ("F1 composers row", 'label: qsTr("Composers")' in q and 'win.setView("composers")' in q),
 ("F1 favourites row", 'label: qsTr("Favourites")' in q and 'win.setView("favourites")' in q),
 ("F2 plus opens sheet", "newPlaylistSheet.open()" in q and 'icon: "plus"' in q),
 ("F3 arrows gated bare", q.count("win.focusIsBare()") >= 4 and "win.nowPlaying" in q.split('Shortcut { sequence: "Up"')[1].split("}")[0]),
 ("F4 menu key", "Qt.Key_Menu" in q and "Qt.Key_F10" in q),
 ("F4 delete playlist/queue", "Keys.onDeletePressed" in q and "removeFromQueue(queueRow.index)" in q),
 ("F4 drag to playlist", "DropArea" in q and "dragPath" in q and "Music.addToPlaylist(plRow.modelData.name" in q),
 ("F4 middle enqueue", "Qt.MiddleButton" in q),
 ("F5 query cleared leaving search", 'if (v !== "search")' in q and "win.query = \"\"" in q),
 ("F5 prune selection", "function pruneSelection()" in q),
 ("F6 np seek interactive", "id: npSeek" in q and "Accessible.onIncreaseAction" in q.split("id: npSeek")[1][:2000]),
 ("F6 honest no-lyrics", q.count("No lyrics for this track.") >= 2),
 ("F6 focus in/out", "function openNowPlaying()" in q and "function closeNowPlaying()" in q),
 ("F7 volume nowbar+mini+np", q.count('label: qsTr("Volume")') >= 4),
 ("F8 track ListView virtualized", "id: trackList" in q and "ListView" in q.split("id: trackList")[0][-200:]),
 ("F8 roving tab", "trackList.focusIndex" in q),
 ("F8 track map cache", "trackMap" in q),
 ("F9 mini clamp", "win.screen" in q and "Math.min(920" in q),
 ("F9 mini seek AT", "id: miniSeek" in q and "activeFocusOnTab: Music.seekable" in q.split("id: miniSeek")[1][:1500]),
 ("F9 scan status visible", "visible: true // batch957" in q),
 ("F10 mirroring", "LayoutMirroring.enabled" in q),
 ("F10 no queue slab/shadow", "#242424" not in q and "Theme.shadowSoft" not in q),
 ("F10 np theme not intrinsic dark", "#232329" not in q and "#17171d" not in q),
]
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
