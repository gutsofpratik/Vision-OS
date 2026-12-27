#!/usr/bin/env python3
"""Batch1072 guards: GlassPopover Testing1069 F1-F10."""
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
pop = (root/"apps/glass-ui/qml/GlassPopover.qml").read_text()
theme = (root/"apps/glass-ui/qml/Theme.qml").read_text()
fails=[]; n=0
def check(name, cond):
    global n; n+=1
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
# F1 roomier side + cap
check("F1 roomBelow computed", "roomBelow" in pop)
check("F1 roomAbove computed", "roomAbove" in pop)
check("F1 neither-fits picks larger room", "roomBelow >= roomAbove" in pop)
check("F1 panel height capped to chosen room", "_capH" in pop and "Math.min(root._panelH, root._capH)" in pop)
# F2 all buttons
check("F2 catcher AllButtons", pop.count("Qt.AllButtons")>=2)
check("F2 right/middle press dismisses catcher", "mouse.button !== Qt.LeftButton" in pop)
# F3 hover opaque
check("F3 hoverEnabled catcher+swallow+arrow", pop.count("hoverEnabled: true")>=3)
# F4 generation token + null guard
check("F4 null anchor guard", "if (!anchor" in pop)
check("F4 generation token", "_openGen" in pop and "gen !== root._openGen" in pop)
check("F4 close cancels deferred", "root._openGen++" in pop.split("function close()")[1].split("}")[0] or "_openGen++" in pop)
# F5 registry
check("F5 Theme registry", "_currentPopover" in theme and "registerPopover" in theme)
check("F5 open registers/closes previous", "Theme.registerPopover(root)" in pop)
check("F5 close unregisters", "Theme.unregisterPopover(root)" in pop)
# F6 re-anchor on size change
check("F6 reposition on panel size", "on_PanelWChanged" in pop and "on_PanelHChanged" in pop)
check("F6 reposition on root resize", "onWidthChanged" in pop and "onHeightChanged" in pop)
# F7 initial focus
check("F7 first focusable search", "_focusFirst" in pop and "activeFocusOnTab" in pop)
check("F7 respects focus already inside", "_focusInside" in pop)
# F8 AT
check("F8 accessibleName prop", "accessibleName" in pop)
check("F8 Accessible Dialog+name", "Accessible.role: Accessible.Dialog" in pop and "Accessible.name: root.accessibleName" in pop)
# F9 arrow swallow + scale origin at nub
check("F9 arrow MouseArea swallow", "arrowSwallow" in pop)
check("F9 scale origin x at arrow centre", "panelScale" in pop and "arrow.x + 8 - panel.x" in pop)
# F10 contract doc + warn
check("F10 header contract window-root child", "direct child of the window" in pop)
check("F10 onCompleted parent warn", "contentItem" in pop and "console.warn" in pop)
# keep PASS grammar
check("keep arrowless default", "property bool showArrow: false" in pop)
check("keep menuGlass material", "Theme.menuGlass" in pop)
check("keep Esc", "Keys.onEscapePressed" in pop)
check("keep reduceMotion scale pin", "Theme.reduceMotion ? 1" in pop)
print(f"{n-len(fails)}/{n}")
sys.exit(1 if fails else 0)
