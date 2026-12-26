#!/usr/bin/env python3
# batch907: Activity Monitor whole-surface (Testing batch903 F1-F10).
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root/"apps/glass-monitor/qml/Main.qml").read_text()
cpp = (root/"apps/glass-monitor/src/backend.cpp").read_text()
checks = [
 ("F1 group identity, no helper action", "selectedIsGroup" in qml and "canAct" in qml and "expand to act on one" in qml),
 ("F1 single selected row", "readonly property bool selected: row.modelData.isGroup" in qml),
 ("F2 validate selection", "function validateSelection()" in qml and "onFilterChanged" in qml),
 ("F2 snapshot sheets", "inspectorPid" in qml and "samplePid" in qml),
 ("F2 backend identity", '"startTicks"' in cpp and "identityMismatch" in cpp),
 ("F3 type-ahead+disclosure+row menu", "typeAhead" in qml and "Keys.onRightPressed" in qml and "rowMenu" in qml and "Qt.RightButton" in qml),
 ("F3 single header tab stop", "activeFocusOnTab: hcell.index === 0" in qml),
 ("F4 modal-gated shortcuts", "modalOpen" in qml and qml.count("!win.modalOpen") >= 5),
 ("F5 h-scroll + cell width", "tableContentWidth" in qml and "contentX" in qml),
 ("F6 stable sort+fold+empty", "tie" in qml and 'normalize("NFD")' in qml and "emptyTitle" in qml),
 ("F7 pause/export honest", "Updates paused" in qml and "Export All Processes" in qml),
 ("F8 fluid+core cap+history caption", "perCore.slice" in qml and "historyCaption" in qml),
 ("F9 icon identity+broken fallback", "iconBroken" in qml and '"vpn"' in qml and 'indexOf("chrom")' not in qml),
 ("F10 RTL+RM+IC", "LayoutMirroring" in qml and "increaseContrast ? 0.045" in qml),
]
bad=0
for name,ok in checks:
    print(("PASS " if ok else "FAIL ")+name); bad += 0 if ok else 1
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
