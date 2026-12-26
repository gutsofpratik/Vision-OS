#!/usr/bin/env python3
# batch882: MenuBar whole-surface (Testing batch879 F1-F10) static checks.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
s = (root/"shell/qml/MenuBar.qml").read_text()
fails=[]
def check(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
# F1 press-drag-release + right/middle
check("F1 DwellArea forwards pressed/released/positionChanged",
      "signal pressed(var mouse)" in s and "signal released(var mouse)" in s
      and "signal positionChanged(var mouse)" in s)
check("F1 title opens on press, drag tracks, release activates",
      "function pressTitle" in s and "function dragTitle" in s
      and "function releaseTitle" in s and "onPressed: function(mouse) { win.pressTitle" in s)
check("F1 right-click accepted, middle click-away",
      "acceptedButtons: Qt.LeftButton | Qt.RightButton" in s
      and "Qt.LeftButton | Qt.RightButton | Qt.MiddleButton" in s)
check("F1 double re-open guard after run", "_lastRunAt" in s)
# F2 scroll into view + clickable chevrons
check("F2 ensureHighlightVisible sets contentY",
      "function ensureHighlightVisible" in s and "menuFlick.contentY =" in s)
check("F2 top+bottom chevrons clickable",
      s.count("chevron-up")>=1 and "menuFlick.contentY = Math.max(0" in s)
# F3 submenu cap/flickable/duplicate label
check("F3 submenu capped + Flickable + y clamped",
      "id: subFlick" in s and "Screen.height - submenuPanel.height" in s)
check("F3 submenu keyed by index not label only",
      "submenuForIndex" in s and "win.submenuForIndex === idx" in s)
# F4 narrow/many/empty
check("F4 title elides + capped, empty app skipped, tray capped",
      "elide: Text.ElideRight" in s and "maxTrayItems" in s
      and 'if (appLabel !== "")' in s and "id: statusRow" in s)
# F5 disabled
check("F5 disabled hover/activate inert",
      "if (menuItem.modelData.enabled === false) return" in s
      and "it.submenu && it.enabled !== false" in s)
# F6 keyboard
check("F6 Space/Tab/Page/digit/Backspace",
      'sequence: "Space"' in s and 'sequence: "Tab"' in s
      and 'sequence: "PgDown"' in s and 'win.typeAhead("0")' in s
      and "function typeBackspace" in s)
check("F6 trackTitle skips empty + Focus/DisplayModes entry",
      "win.itemsFor(win.titles[i].id).length > 0" in s)
check("F6 auto-hidden AT reveal", "Show menu bar" in s)
# F7 locked/hidden
check("F7 barContent gated on locked, AT ignored when hidden",
      "enabled: win.barShown && !ShellState.locked" in s
      and "Accessible.ignored: !win.barShown || ShellState.locked" in s)
check("F7 toggle/run locked guard", s.count("if (ShellState.locked) return")>=3)
# F8 AT
check("F8 tray appName fallback + title expanded + rows focusable",
      "modelData.appName" in s.split("Accessible.name: modelData.tooltip")[1][:200]
      and "Expanded" in s and s.count("Accessible.focusable: true")>=2)
check("F8 clock label width bounded", "width: 90" in s)
# F9 RTL
check("F9 RTL mirroring + chevron + mirrored arrows",
      "LayoutMirroring.enabled: win.rtl" in s and '"chevron-left"' in s
      and "win.rtl ? -1 : 1" in s)
# F10 detail/motion/material
check("F10 shortcut elided bounded", s.count("width: 54")>=1 and "width: 74" in s)
check("F10 transformOrigin follows clamp/flip",
      "transformOrigin: win.menuX <= x + 1" in s)
check("F10 reduceMotion fades", s.count("Theme.reduceMotion ? 0")>=3)
check("F10 RT/IC alone solidify, Clear untouched",
      "readonly property bool solidBar: Theme.reduceTransparency" in s)
check("batch882 marker", "batch882" in s)
print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
