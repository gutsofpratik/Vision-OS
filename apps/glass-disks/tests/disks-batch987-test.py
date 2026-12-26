#!/usr/bin/env python3
# batch987: Testing batch984 F1-F10 static checks (Disks).
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root/"apps/glass-disks/qml/Main.qml").read_text()
b = (root/"apps/glass-disks/src/backend.cpp").read_text()
h = (root/"apps/glass-disks/src/backend.h").read_text()
checks = [
 ("F1 smart commit-together+clear+health row",
  b.index("if (m_busy)") < b.index("m_smartDevice = device") if "m_smartDevice = device" in b else False),
 ("F1b smart uuid identity + clear on vanish",
  "m_smartUuid" in b and "m_smartUuid" in h and "smartDevice === win.selected().device" in q),
 ("F2 eject gated sidebar+busy+autorepeat",
  "activeFocusOnTab: visible && win.sidebarVisible && !Disks.busy" in q and q.count("isAutoRepeat") >= 5),
 ("F3 shared row height",
  "function rowHeight" in q and "height: win.rowHeight" in q and "28" not in q.split("selectedRowY")[1].split("}")[0]),
 ("F4 menu applicable only",
  "var items = []" in q and "Not removable" not in q and "why:" not in q.split("openVolumeMenu")[1].split("volumeMenu.openAt")[0]),
 ("F5 return/menu/dblclick/clamp/home/type",
  all(x in q for x in ["Key_Menu","onDoubleClicked","Math.max(0, Math.min","Key_Home","typeBuffer"])),
 ("F6 reserved not other volumes",
  "Other Volumes" not in q and "other volumes" not in q and "Reserved" in q),
 ("F7 device path/model/group label",
  "value: win.selected() ? win.selected().device" in q and "External Disk" in q and 'qsTr("Owners")' not in q),
 ("F8 reconcile vanished selection",
  "reconcileSelection" in q and "selectionNote" in q),
 ("F9 accentInk role/eject + theme bar",
  "#5a5a62" not in q and "#a9a9b2" not in q and "reservedColor" in q and q.count("Theme.accentInk") >= 4),
 ("F10 no dead dialog + mount verb + guarded shortcuts + scrollbar/live",
  "confirmDestructive" not in q and "confirmDialog" not in q and "Volume +" not in b
  and q.count("GlassScrollBar") >= 2 and "Accessible.liveRegion" in q
  and 'enabled: !volumeMenu.shown' in q),
]
# F1 ordering detail: busy check inside checkSmart before smartDevice assign
cs = b[b.index("void DisksBackend::checkSmart"):]
checks[0] = (checks[0][0], cs.index("if (m_busy)") < cs.index("m_smartDevice ="))
fails = [n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
