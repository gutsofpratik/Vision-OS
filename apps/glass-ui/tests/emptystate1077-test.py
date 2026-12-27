#!/usr/bin/env python3
"""Batch1077 guards: EmptyState Testing1074 F1-F10 (static, not VM)."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
s = (root / "apps/glass-ui/qml/EmptyState.qml").read_text()
fails = []; n = 0
def ck(name, cond):
    global n; n += 1
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

# F1: every Text sink is PlainText (glyph/title/detail = 3)
ck("F1 three PlainText sinks", s.count("textFormat: Text.PlainText") == 3)
ck("F1 no AutoText/RichText", "AutoText" not in s and "RichText" not in s)
# F2: one StaticText element, children ignored
ck("F2 root StaticText", "Accessible.role: Accessible.StaticText" in s)
ck("F2 root name title+detail", 'Accessible.name:' in s and '". "' in s)
ck("F2 children ignored >=4", s.count("Accessible.ignored: true") >= 4)
# F3: title wraps to 2 lines then elides
ck("F3 title WordWrap+2+elide", bool(re.search(
    r"maximumLineCount: 2.*?elide: Text\.ElideRight|elide: Text\.ElideRight.*?maximumLineCount: 2", s, re.S))
    and s.count("wrapMode: Text.WordWrap") >= 1)
# F4: detail WrapAnywhere + cap + elide
ck("F4 detail WrapAnywhere", "wrapMode: Text.WrapAnywhere" in s)
ck("F4 detail capped+elide", "maximumLineCount: 6" in s and s.count("elide: Text.ElideRight") >= 2)
# F5: size contract
ck("F5 implicitWidth 340", "implicitWidth: 340" in s)
ck("F5 width clamps to parent", "Math.min(340, parent.width)" in s)
ck("F5 no bare width:340", not re.search(r"(?m)^\s*width: 340\s*$", s))
# F6: whitespace is not content
for p in ("glyph", "icon", "title", "detail", "actionLabel"):
    ck(f"F6 {p} trim test", f"root.{p}.trim().length > 0" in s)
# F7: glyph fit + RTL mirror of directional glyphs + contract doc
ck("F7 glyph fontSizeMode Fit", "fontSizeMode: Text.Fit" in s)
ck("F7 glyph single line elide/clip", "maximumLineCount: 1" in s and "clip: true" in s)
ck("F7 RTL directional mirror", "Qt.RightToLeft" in s and "xScale:" in s)
ck("F7 single-glyph contract documented", "single glyph" in s.lower())
# F8: unknown icon falls back to info, warn kept, no magenta face
ck("F8 IconMap validation", 'import "IconMap.js" as IconMap' in s and "IconMap.map[" in s)
ck("F8 fallback info", '"info"' in s and "_effectiveIcon" in s)
ck("F8 console.warn kept", "console.warn" in s)
ck("F8 no magenta in EmptyState", "#ff00ff" not in s)
# F9: optional action inside Column + pass-through contract, no default chrome
ck("F9 actionLabel+signal", "property string actionLabel" in s and "signal actionClicked()" in s)
ck("F9 GlassButton only when set", "GlassButton" in s and "visible: root._hasAction" in s)
ck("F9 pass-through documented", "pass" in s.lower() and "MouseArea" in s)
ck("F9 no MouseArea/Keys/focus steal on root", "MouseArea {" not in s and "Keys." not in s
   and "activeFocusOnTab" not in s)
# F10: halo, no milky slab
ck("F10 GlassIcon haloColor passed", "haloColor:" in s)
ck("F10 text halo style", "styleColor:" in s)
ck("F10 root stays transparent (no slab fill)", 'color: "transparent"' in s)
# Defaults preserved (jo hai wahi): spacing/rhythm + icon size unchanged
ck("default spacing 8 + icon 36", "spacing: 8" in s and "width: 36; height: 36" in s)
print(f"{n - len(fails)}/{n} checks passed")
sys.exit(1 if fails else 0)
