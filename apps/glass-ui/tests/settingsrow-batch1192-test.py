#!/usr/bin/env python3
# batch1192: SettingsRow whole-surface (Testing batch1189 F1-F10).
# Static harness only -- NOT VM proof.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
sr = (root / "apps/glass-ui/qml/SettingsRow.qml").read_text()
checks = []
def check(name, ok): checks.append((name, bool(ok)))

# F1 AT: stamp only primary, never every child; no value-Text stamp;
# seg/slider description bindings preserved; stamps clear/update.
check("F1 no stamp-every-child loop",
      "c.Accessible.description = root.detail" not in sr
      and "c.Accessible.name = root.label" not in sr)
check("F1 tracked stamps clear on empty",
      "_stampedName" in sr and "_stampedDesc" in sr
      and 'Accessible.name = ""' in sr
      and 'Accessible.description = ""' in sr)
check("F1 seg/slider own description preserved",
      "_ownsDescription" in sr and "changed" in sr and "moved" in sr)
check("F1 own label re-followed via labelChanged hook",
      "labelChanged" in sr and "accessibleNameChanged" in sr)
check("F1 value rows label un-ignored when no primary",
      "_hasPrimary" in sr and "Accessible.ignored: root._hasPrimary" in sr)
# F2 primary: activatable only, visible+opacity+enabled, skip Text,
# segmented cycles, value row never focus-steals.
check("F2 primary activatable-only gate",
      "_isActivatable" in sr and "activeFocusOnTab !== undefined" not in sr
      and "opacity > 0" in sr)
check("F2 segmented row click cycles",
      "_cycleSegmented" in sr and "_select" in sr)
check("F2 no focus steal without primary",
      "if (!c) return" in sr)
# F3 arrows across sections + non-row focusables, modifiers, Home/End,
# ancestor chain in _firstFocusable.
check("F3 pane-scope arrow walk",
      "_paneScope" in sr and "_collectTargets" in sr)
check("F3 modified keys ignored",
      "Qt.ControlModifier" in sr and "Qt.ShiftModifier" in sr)
check("F3 Home/End + toggle Left/Right",
      "Qt.Key_Home" in sr and "Qt.Key_End" in sr
      and "Qt.Key_Left" in sr and "Qt.Key_Right" in sr)
check("F3 ancestor chain checked",
      "_chainLive" in sr)
# F4 press wash, drag re-arm via release, double guard, right falls through.
check("F4 press/hover wash", "rowWash" in sr and "Theme.hover" in sr)
check("F4 release activation re-arms", "onReleased" in sr and "_pressArmed" in sr)
check("F4 double-click single-fire guard", "_lastActivate" in sr)
check("F4 right/middle fall through",
      "acceptedButtons: Qt.LeftButton" in sr
      and "Qt.AllButtons" not in sr)
# F5 wheel only to scrollable Flickable, horizontal passes, seg/slider
# wheel adjusts, tooltip only over truncated text.
check("F5 wheel scrollable-only deferral",
      "_canScroll" in sr and "contentHeight" in sr and "interactive" in sr)
check("F5 horizontal wheel passes", "angleDelta.x" in sr)
check("F5 tooltip over text only", "_overText" in sr and "mouseX" in sr)
# F6 PlainText, trim emptiness, separator at height 0, icon-only/unknown.
check("F6 PlainText label+detail", sr.count("textFormat: Text.PlainText") >= 2)
check("F6 trim-aware emptiness", ".trim()" in sr)
check("F6 separator suppressed at zero height",
      "root.height > 0" in sr and "_derivedLast" in sr)
check("F6 unknown icon collapses inset", "rowIcon.known" in sr)
check("F6 icon-only tooltip/name fallback", "_iconOnly" in sr)
# F7 stack on remaining text width, capped/clipped control slot, Layout min.
check("F7 stack on remaining width", "_textWUnstacked" in sr and "< 80" in sr)
check("F7 control slot capped+clipped",
      "clip: true" in sr and "Math.min(implicitWidth" in sr)
check("F7 Layout minimum height", "Layout.minimumHeight" in sr)
# F8 RTL stacked inset, Row direction, ancestor mirroring.
check("F8 RTL stacked x from inset",
      "root.width - root._inset - width" in sr)
check("F8 Row layoutDirection mirrors",
      "layoutDirection: root._rtl" in sr)
check("F8 ancestor mirroring walked", "_ancestorRtl" in sr
      or "LayoutMirroring.childrenInherit" in sr)
# F9 disabled detail legible, dim from activatable state, hairline floor.
check("F9 disabled detail disabledText",
      "color: root._dimmed ? Theme.disabledText : Theme.muted" in sr)
check("F9 separator hairline floor", "color: Theme.hairline" in sr)
# F10 hide/fade focus relinquish + AT ignore, derived last, unhook removed.
check("F10 focus relinquished on hide/fade",
      "_relinquishFocus" in sr and "onVisibleChanged" in sr)
check("F10 derived last from visible siblings", "_derivedLast" in sr)
check("F10 unhook removed controls", "disconnect" in sr and "_unhook" in sr)
check("batch1192 marker", "batch1192" in sr)
# No own fill: Clear stays truly clear (wash is hover/press only).
check("Clear no resting fill", "color: Theme.grouped" not in sr)

failed = [n for n, ok in checks if not ok]
for n, ok in checks:
    print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(failed)}/{len(checks)}")
sys.exit(1 if failed else 0)
