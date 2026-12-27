#!/usr/bin/env python3
# batch1152: GlassSectionLabel whole-surface (Testing batch1149 F1-F10).
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
s = read("apps/glass-ui/qml/GlassSectionLabel.qml")
cal = read("apps/glass-calendar/qml/Main.qml")
tr = read("apps/glass-translate/qml/Main.qml")
checks = []
def ck(n, ok): checks.append((n, bool(ok)))
ck("F1 constant AlignLeft/ElideRight, no double-flip",
   "horizontalAlignment: Text.AlignLeft" in s and "elide: Text.ElideRight" in s
   and "ElideLeft" not in s and "AlignRight" not in s)
ck("F2 disabled ink legible + IC lift, wired to sync",
   "0.55" not in s and "Theme.increaseContrast" in s
   and cal.count("enabled: !Calendar.syncing") >= 8)
ck("F3 empty/whitespace collapse + AT ignored",
   "_empty" in s and "visible: !_empty" in s and "Accessible.ignored" in s)
ck("F4 tooltip only when truncated",
   "GlassTooltip" in s and "root.truncated" in s)
ck("F5 Heading role, description, live announce",
   "Accessible.Heading" in s and "Accessible.description" in s
   and "Accessible.announce" in s and "live: true" in cal and "live: true" in tr)
ck("F6 focusTarget click, no-button fallthrough",
   "focusTarget" in s and "Qt.NoButton" in s and "forceActiveFocus" in s
   and "focusTarget: acctServer" in cal and "focusTarget: evLocation" in cal)
ck("F7 spacing/tracking contract + On My Vision uses component",
   "font.letterSpacing: 0.2" in s and "bottomPadding: 2" in s
   and 'SectionLabel { text: qsTr("On My Vision")' in cal)
ck("F8 single-line clamp + sanitised AT name",
   "maximumLineCount: 1" in s and "Text.NoWrap" in s and "_clean" in s)
ck("F9 caller overrides clamped",
   "_clampPad" in s and "onWidthChanged" in s and "onHeightChanged" in s)
ck("F10 inactive window quiets label",
   "Window.window" in s and "_windowActive" in s)
ck("PlainText kept", "textFormat: Text.PlainText" in s)
bad = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(bad)}/{len(checks)} pass")
sys.exit(1 if bad else 0)
