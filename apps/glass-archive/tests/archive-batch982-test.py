# batch982
import pathlib,sys
s=pathlib.Path(__file__).resolve().parents[1].joinpath("qml/Main.qml").read_text()
checks=[
 ("F1 no undefined path id, focus Open button", "path.forceActiveFocus" not in s and "openBtn.forceActiveFocus" in s),
 ("F2 selection keyed by row id not name", "selectedIds" in s and "selectedNames:" not in s and "isSelected(row" not in s),
 ("F3 unsafe guard all extract routes", "canExtractSelection" in s and "selectedUnsafe" in s and s.count("canExtract")>=4),
 ("F4 dead Copy/Paste dropped, Extract mode-gated", '"app:copy"' not in s and '"app:paste"' not in s and 'win.mode === "open"' in s.split("onMenuAction")[1].split("requestExtract")[0]),
 ("F5 mode focus + filter clamp + Esc clear", "focusModePane" in s and "contents.currentIndex = -1" in s and "onEscapePressed" in s),
 ("F6 empty vs failed vs none", "emptyArchive" in s and "couldn't list" in s.lower() or "could not list" in s.lower()),
 ("F7 space/typeahead/context/scrollbar/validate", all(x in s for x in ["Key_Space","typeAhead","GlassContextMenu","GlassScrollBar","addPath.text.trim()"])),
 ("F8 narrow wrap", "narrow" in s and "Flow" in s),
 ("F9 AT live + RTL mirroring", "Accessible.liveRegion" in s and "LayoutMirroring.enabled" in s),
 ("F10 reduceMotion gated + glass cards + cached model", "visibleCache" in s and "Qt.rgba(0, 0, 0, 0.035)" not in s and s.count("Theme.reduceMotion ? 0")>=6),
]
bad=0
for n,ok in checks:
 print(("PASS " if ok else "FAIL ")+n); bad+=0 if ok else 1
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
