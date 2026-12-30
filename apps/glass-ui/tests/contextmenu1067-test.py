#!/usr/bin/env python3
"""Batch1067 guard: Testing1064 F1-F10 GlassContextMenu."""
import pathlib, sys
ROOT=pathlib.Path(__file__).resolve().parents[3]
menu=(ROOT/"apps/glass-ui/qml/GlassContextMenu.qml").read_text()
fails=[]; count=0
def check(c,m):
    global count; count+=1
    if not c: fails.append(m)
def has(s,m=None): check(s in menu, m or s)
def cnt(s,n,m=None): check(menu.count(s)>=n, m or f"{s} x{n}")
# F1
cnt("textFormat: Text.PlainText",6,"F1 PlainText x6")
# F2
has("root._rowOffset(root.model, i)","F2 parent ensureVisible rowOffset")
has("root._rowOffset(root._subModel, i)","F2 sub ensureVisible rowOffset")
check("const y = i * root.rowHeight" not in menu,"F2 no i*rowHeight")
# F3
has("Qt.Key_Tab","F3 Tab"); has("Qt.Key_Backtab","F3 Backtab")
has("Qt.Key_PageDown","F3 PageDown"); has("Qt.Key_PageUp","F3 PageUp")
has("function page(","F3 page fn")
# F4
has("_panelWidth","F4 panelWidth clamp"); has("_subPanelWidth","F4 sub width clamp")
has("_panelHeight","F4 panelHeight clamp")
check("Math.max(120, root.height - 8)" not in menu,"F4 no 120 floor")
# F5
has("TextMetrics","F5 TextMetrics"); has("advanceWidth","F5 advanceWidth")
check("e.label.length * 7.2" not in menu,"F5 no char-count label")
check("tail.length * 6.8" not in menu,"F5 no char-count tail")
cnt("elide: Text.ElideRight",6,"F5 elide label+tail+glyph")
has("0.38","F5 tail cap 38%")
has("displays","F5 duplicate displays"); has("_triggerId","F5 dup trigger id")
# painted tail: why wins when disabled in metrics
has("e.enabled === false && e.why !== undefined","F5 painted tail metrics")
# F6
has("hasEnabled","F6 hasEnabled"); has("if (!root._metrics.hasEnabled) return","F6 empty never opens")
# F7
has("_rtl","F7 rtl"); has("Qt.RightToLeft","F7 layoutDirection")
has('"chevron-left"',"F7 chevron-left")
# F8
cnt("Accessible.role: Accessible.PopupMenu",2,"F8 menu role root+panel")
cnt("Accessible.selected:",2,"F8 selected x2")
cnt("Accessible.focusable: row.enabledRow",1,"F8 focusable parent")
cnt("Accessible.focusable: subRow.enabledRow",1,"F8 focusable sub")
has("_atHasSub","F8 honest sub AT")
# F9
has("onPressed:","F9 press"); has("onPositionChanged:","F9 drag track")
has("onReleased:","F9 release selects"); has("_rowAt","F9 rowAt")
has("root._shown || exitHold.running","F9 catcher through fade")
# F10
has("_typeBuffer","F10 type buffer"); has("800","F10 buffer timeout")
has("normalize(","F10 normalised type-select")
has("revalidate","F10 model revalidate")
print(f"contextmenu1067 guard {count-len(fails)}/{count}")
for f in fails: print("FAIL",f)
sys.exit(1 if fails else 0)
