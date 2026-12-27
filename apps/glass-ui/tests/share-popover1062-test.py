#!/usr/bin/env python3
"""Batch1062 guards: GlassSharePopover Testing1059 F1-F10."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
share = (root / "apps/glass-ui/qml/GlassSharePopover.qml").read_text()
pop = (root / "apps/glass-ui/qml/GlassPopover.qml").read_text()
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

# F1 markup: every Text sink PlainText (6 sinks)
check("F1 six PlainText", share.count("textFormat: Text.PlainText") == 6)
check("F1 no RichText", "RichText" not in share and "StyledText" not in share)
# F2 keyboard
for t in ["property int currentIndex", "function move(dir)",
          "function activate(i)", "Qt.Key_Down", "Qt.Key_Up",
          "Qt.Key_Tab", "Qt.Key_Backtab", "Qt.Key_Home",
          "Qt.Key_End", "Qt.Key_Return", "Qt.Key_Enter",
          "Qt.Key_Space", "Qt.Key_Escape", "type-select",
          "ControlModifier", "_spaceArmed", "Keys.onReleased",
          "root.currentIndex = row.index"]:
    check("F2 " + t, t in share)
check("F2 move skips disabled/sep/empty",
      "_enabledAt(i)" in share and "!r.separator && !r.empty" in share)
check("F2 base Tab trap", "Keys.onTabPressed" in pop
      and "Keys.onBacktabPressed" in pop)
check("F2 focus restore anchor",
      "_anchor.forceActiveFocus()" in pop)
check("F2 keyboard pill", "row._current" in share)
# F3 scroll
for t in ["Flickable", "clip: true", "GlassScrollBar",
          "_maxRowsH: 420", "Math.min(root._rowsH",
          "boundsBehavior: Flickable.StopAtBounds",
          "interactive: true", "contentHeight: rowsCol.implicitHeight"]:
    check("F3 " + t, t in share)
check("F3 height bound to panel",
      "parent.height - root._headerH" in share)
check("F3 ensure visible on keyboard",
      "rowsFlick.contentY" in share)
# F4 dead header / empty / null
check("F4 header from content",
      "root.subtitle.length > 0 || root.icon.length > 0" in share)
check("F4 panelHeight uses _headerH",
      "panelHeight: root._headerH" in share)
check("F4 empty cannot open", "canOpen: root.model" in share
      and "!root.canOpen) return" in pop)
check("F4 null row height 0", "return !r ? 0" in share)
check("F4 null delegate guarded", "!row.modelData ||" in share)
# F5 press/drag/double/fade/right-middle
check("F5 pressed visual", "area.pressed" in share)
check("F5 rows inert closing", "enabled: root.shown" in share)
check("F5 activate guard shown", "if (!root.shown" in share)
check("F5 all buttons row",
      share.count("Qt.RightButton") >= 1
      and "Qt.MiddleButton" in share)
check("F5 left only activates",
      "mouse.button === Qt.LeftButton" in share)
check("F5 catchers through fade", pop.count("active: root.visible") == 2)
check("F5 base all buttons", pop.count("Qt.AllButtons") >= 2)
# F6 detail/duplicates
check("F6 detail capped", "parent.width * 0.38" in share)
check("F6 detail elide", share.count("elide: Text.ElideRight") >= 4)
check("F6 label minimum", "Math.max(40," in share)
check("F6 duplicate suffix", '" (" + seen + ")"' in share)
check("F6 id-less uses display", ": root._displayLabel(i)" in share)
# F7 AT
for t in ["Accessible.Grouping", "Accessible.Separator",
          "Accessible.StaticText", "Accessible.ignored: row._sep",
          "Accessible.focusable: row._enabled",
          "Accessible.description", 'qsTr("Disabled")']:
    check("F7 " + t, t in share)
check("F7 header AT name", "Accessible.name: [root.title" in share)
check("F7 empty not pressable",
      "row._empty ? Accessible.StaticText" in share)
# F8 RTL/narrow
check("F8 RTL mirroring", "LayoutMirroring.enabled" in share
      and "Qt.RightToLeft" in share)
check("F8 narrow labelX", "row.width < 220" in share)
check("F8 detail dropped narrow", "row.width >= 200" in share)
check("F8 header width clamped", "Math.max(0, parent.width - x - 8)" in share)
# F9 icon failure/disabled
check("F9 error fallback", "status === Image.Error" in share
      and "_iconFailed" in share)
check("F9 glyph on failure", "|| row._iconFailed" in share)
check("F9 image dimmed disabled",
      share.count("Theme.menuDisabledOpacity") >= 3)
# F10 material/reposition
check("F10 firmer fill", "0.90 + Theme.glassAlpha" in share)
check("F10 tinted charcoal not white",
      "Qt.rgba(0.13, 0.13, 0.14" in share)
check("F10 solid glass", "Theme.solidGlass" in share)
check("F10 reposition resize", "onWidthChanged: root._reposition()" in pop
      and "onHeightChanged: root._reposition()" in pop)
check("F10 reposition panel size",
      "onPanelHeightChanged: root._reposition()" in pop)
check("F10 anchor stored", "root._anchor = anchor" in pop)
# invariants
check("grey pill never accent",
      "Theme.popoverRowHover" in share
      and "color: Theme.appAccent\n" not in share)
check("no shadow added", "shadow" not in share.lower())
print(f"share-popover1062: {n - len(fails)}/{n} passed")
sys.exit(1 if fails else 0)
