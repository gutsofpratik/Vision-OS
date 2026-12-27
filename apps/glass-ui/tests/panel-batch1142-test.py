#!/usr/bin/env python3
# batch1142: GlassPanel whole surface (Testing batch1139 F1-F10).
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
panel = read("apps/glass-ui/qml/GlassPanel.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
grouped = read("apps/glass-ui/qml/GroupedSection.qml")
ctx = read("apps/glass-ui/qml/GlassContextMenu.qml")
weather = read("apps/glass-weather/qml/Main.qml")
music = read("apps/glass-music/qml/Main.qml")
checks = []
def ck(name, ok): checks.append((name, bool(ok)))
# F1 frosted default, no sharp ghosting; floating clear overrides gone
ck("F1 default fill is panelGlass frost", "color: Theme.panelGlass" in panel and "property alias color: fill.color" in panel)
ck("F1 panelGlass token near-opaque frost", "readonly property color panelGlass" in theme
   and "0.72 + glassAlpha * 0.20" in theme)
ck("F1 weather copyPill/search frost", weather.count("color: Theme.panelGlass") >= 2)
ck("F1 music nowBar frost", "color: Theme.panelGlass" in music)
ck("F1 no fake backdrop claim", "refraction is\n    // the compositor" not in panel
   and "no in-window backdrop blur" in panel)
# F2 charcoal dark / milky light only as Tinted
for tok in ("glass", "glassStrong", "panelGlass"):
    m = re.search(r"readonly property color %s:.*?(?=\n    readonly property|\n    property )" % tok, theme, re.S)
    body = m.group(0) if m else ""
    ck("F2 %s dark charcoal not white" % tok, "Qt.rgba(0.13, 0.13, 0.14" in body
       and "Qt.rgba(1, 1, 1, dark" not in body)
ck("F2 light milky scales with glassAlpha", "Qt.rgba(1, 1, 1, 0.04 + glassAlpha * 0.50)" in theme)
# F3 children clipped to panel bounds
ck("F3 clip true", re.search(r"^\s*clip: true", panel, re.M))
# F4 hairlineWidth + RT strengthening, border.width 0 stays 0
ck("F4 border default hairlineWidth", "border.width: Theme.hairlineWidth" in panel
   and "property alias border: fill.border" in panel)
ck("F4 RT border firms like shell", "readonly property color panelHairline" in theme
   and "Qt.rgba(1, 1, 1, 0.30)" in theme and "Qt.rgba(0, 0, 0, 0.22)" in theme
   and "border.color: Theme.panelHairline" in panel)
# caller scan: no GlassPanel block defeats F4 with literal 1/hairline
bad = []
for q in sorted(R.glob("apps/*/qml/*.qml")):
    txt = q.read_text()
    for m in re.finditer(r"(?:GlassPanel|component \w+: GlassPanel)\s*\{", txt):
        blk = txt[m.start():m.start()+700]
        head = blk.split("\n\n")[0]
        if "border.width: 1" in head or "border.color: Theme.hairline;" in head:
            bad.append(str(q.relative_to(R)))
ck("F4 no panel caller literal border", not bad)
ck("F4 grouped/ctx use hairlineWidth", "border.width: Theme.hairlineWidth" in grouped
   and ctx.count("border.width: Theme.hairlineWidth") >= 2)
# F5 dead API + stale headers gone
ck("F5 edgeOverlays gone everywhere", "edgeOverlays" not in panel and "edgeOverlays" not in grouped)
ck("F5 rim cache gone", "_rimInset" not in panel and "_innerRadius" not in panel)
ck("F5 no sheen/glow/specular promise", "diagonal sheen" not in panel
   and "sheen, inner glow" not in ctx and "rim/sheen now carries" not in theme)
# F6 floating panels absorb input, in-flow pass wheel through
ck("F6 absorber MouseArea all buttons+wheel", "acceptedButtons: Qt.LeftButton" in panel
   and "Qt.RightButton" in panel and "Qt.MiddleButton" in panel and "onWheel" in panel)
ck("F6 absorber only floating z>0", "enabled: root.z > 0" in panel)
# F7 radiusPanel token + clamp half short side
ck("F7 default radiusPanel", "property real radius: Theme.radiusPanel" in panel)
ck("F7 radius clamped", "Math.min(root.radius, root.width / 2, root.height / 2)" in panel)
# F8 antialiased edge
ck("F8 antialiasing", "antialiasing: true" in panel)
# F9 AT-transparent unless caller labels it; no tab focus
ck("F9 Accessible ignored when unlabelled", "Accessible.ignored:" in panel
   and "Accessible.name.length === 0" in panel)
ck("F9 no tab focus", "activeFocusOnTab: false" in panel)
# F10 inactive window material quiets, content untouched
ck("F10 Window.active binding", "Window.window" in panel and ".active" in panel)
ck("F10 fill dims inactive", "_windowActive ? 1 : 0.72" in panel)
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print("%d/%d" % (len(checks)-len(fails), len(checks)))
sys.exit(1 if fails else 0)
