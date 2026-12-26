#!/usr/bin/env python3
"""Batch722: Testing batch719 Dock F1-F10 static harness (NOT VM)."""
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[2]
q = (root / "shell/qml/Dock.qml").read_text()
fails = []
def check(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

# F1 fit-to-screen shrink
check("F1 fitScale from screen along-axis", "fitScale" in q and "bdScreenW" in q and "bdScreenH" in q)
check("F1 iconSize scaled by fit", "prefIconSize * win.fitScale" in q)
# geometry simulation of the shipped formula
def fit(n, screen, ui=1.5, base=38):
    pref = base*ui; needed = 25*ui + (n+2)*(base+7)*ui
    avail = max(120, screen - 16*ui)
    return min(1.0, avail/needed), needed
for n, scr in [(10,1920),(40,1920),(60,1280),(30,1080)]:
    s, needed = fit(n, scr)
    check(f"F1 sim n={n} scr={scr} fits", 25*1.5*s + (n+2)*45*1.5*s <= scr)
check("F1 normal dock unshrunk", fit(10,1920)[0] == 1.0)
# F2 auto-hide holds for stack/preview
check("F2 plateHidden holds stack+preview",
      "!win.stackOpen && !win.previewShown" in q)
check("F2 stack/preview open reveals", q.count("win.revealed = true") >= 3)
check("F2 hideTimer guards panels", "win.stackOpen || win.previewShown" in q)
# F3 preview wraps, all windows, bounded
check("F3 no slice(0, 6) truncation", "slice(0, 6)" not in q)
check("F3 preview Grid cols/rows", "previewCols" in q and "previewCardH" in q)
# F4 keyboard route + focus ring
check("F4 kbIndex + move/activate", "kbIndex" in q and "kbMove" in q and "kbActivate" in q)
check("F4 focus ring on cells", q.count("Theme.focusRing") >= 3)
check("F4 stack/preview kb index", "kbStackIndex" in q and "kbCardIndex" in q)
# F5 press-open, ctrl-click, stack press-hold
check("F5 ctrl-click opens menu", "Qt.ControlModifier" in q)
check("F5 menu opens on press", "menuPressAt" in q)
check("F5 stack pressAndHold", q.count("onPressAndHold") >= 2)
# F6 no auto-close timers
check("F6 8s/15s panel timers gone",
      "interval: 8000" not in q and "interval: 15000; running: win.stackOpen" not in q)
# F7 bounded tooltip + widened context
check("F7 tooltip capped+elide", "tipMaxWidth" in q and "elide: Text.ElideRight" in q)
check("F7 context width from longest label", "contextLongest" in q and "TextMetrics" in q)
check("F7 context not fixed 200", "width: 200; height: contextCol" not in q)
# F8 AT truth
check("F8 launcher toggle description", "toggle the Apps launcher" in q)
check("F8 minimise description", "minimise" in q.split("Accessible.description")[1][:600])
check("F8 badge in AT", "badgeFor(cell.modelData.name)" in q and "notifications" in q)
check("F8 downloads stack description", "show recent Downloads" in q)
check("F8 preview close AT", 'qsTr("Close ")' in q or '"Close "' in q)
# F9 no header/glyphs
check("F9 context header gone", "text: win.contextName; color: win.ctxMuted" not in q)
check("F9 row glyph gone", "name: ctxItem.modelData.glyph" not in q)
# F10 exact hover identity + Alt key tracking
check("F10 exact hoverKey", "hoverKey" in q)
check("F10 prefix clear gone", "hoverLabel.indexOf(\n" not in q and "indexOf(cell.modelData.name) === 0" not in q)
check("F10 Alt key events", "Qt.Key_Alt" in q)
# invariants
check("Clear plate kept", "clearPlate: true" in q)
check("no Confirm Update", "Confirm Update" not in q)
print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
