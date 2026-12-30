#!/usr/bin/env python3
"""GlassTooltip guard (frontend batch1082, Testing1079 F1-F10)."""
import pathlib, sys
repo = pathlib.Path(__file__).resolve().parents[3]
tip = (repo / "apps/glass-ui/qml/GlassTooltip.qml").read_text()
theme = (repo / "apps/glass-ui/qml/Theme.qml").read_text()
bar = (repo / "shell/qml/MenuBar.qml").read_text()
checks = [
    ("F1 PlainText label", "textFormat: Text.PlainText" in tip),
    ("F2 clamp x in window", "Math.max(margin, Math.min(cx - pw / 2" in tip),
    ("F2 flip side when no room", "yAbove >= margin" in tip
     and "yBelow + ph <= winH - margin" in tip),
    ("F3 pill reparents to window overlay",
     "pill.parent = overlay" in tip and "contentItem" in tip),
    ("F3 orphan pill destroyed with component",
     "Component.onDestruction" in tip and "pill.parent = root" in tip),
    ("F4 press dismisses without grabbing input",
     "TapHandler {" not in tip and "WheelHandler {" not in tip
     and "onAnchorPressedChanged" in tip
     and "_suppressed = true" in tip),
    ("F5 keyboard focus is a trigger",
     "parent.activeFocus" in tip and "keyboardNavigation" in tip),
    ("F5 Accessible ToolTip role+name",
     "Accessible.role: Accessible.ToolTip" in tip
     and "Accessible.name: root._displayText" in tip),
    ("F6 near-opaque tooltipGlass material",
     "color: Theme.tooltipGlass" in tip
     and "tooltipGlass" in theme and "0.97" in theme),
    ("F6 GlassPanel rim/sheen, no shadow",
     "GlassPanel" in tip and "shadow" not in tip.lower().split("no tooltip shadow")[0][-200:]),
    ("F7 ancestor live walk wired",
     "_computeLive" in tip and "visibleChanged.connect" in tip
     and "enabledChanged.connect" in tip),
    ("F7 window deactivation latch", "_deactivated" in tip
     and "onActiveChanged" in tip),
    ("F8 wrap capped 3 lines elide",
     "wrapMode: Text.WordWrap" in tip
     and "maximumLineCount: 3" in tip
     and "elide: Text.ElideRight" in tip),
    ("F8 whitespace/newlines normalized",
     r'replace(/\s+/g, " ")' in tip),
    ("F9 tokens not literals",
     "font.pixelSize: Theme.subhead" in tip
     and "radius: Theme.radiusChip" in tip
     and "Theme.tooltipH" in tip and "Theme.tooltipGap" in tip
     and "Theme.tooltipMaxW" in tip
     and "tooltipGap" in theme and "tooltipMaxW" in theme),
    ("F10 no per-instance delayMs",
     "property int delayMs" not in tip
     and "Theme.tooltipDelayMs" in tip
     and "Math.max(0, Theme.tooltipDelayMs)" in tip),
    ("shell bar grows for tray tag",
     "trayTipShown" in bar and "onTipVisibleChanged" in bar),
    ("tipVisible exposed for shell", "readonly property bool tipVisible" in tip),
]
bad = [n for n, ok in checks if not ok]
for n, ok in checks:
    print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(bad)}/{len(checks)}")
sys.exit(1 if bad else 0)
