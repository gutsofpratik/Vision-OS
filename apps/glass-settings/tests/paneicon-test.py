#!/usr/bin/env python3
"""batch857: PaneIcon Settings sidebar chip (Testing batch854 F1-F10).

Static/structural proof only (harness, NOT VM): stable untranslated
pane ids, selected/inactive/disabled chip states, white glyph
contrast >= 4.5:1 at the gradient top for every chip, RT flatten +
IC border, AT-ignored decorative chip, one clamped size input,
antialiasing, distinct chip identities, no fill-weight fiction,
hoisted maps, RTL caller mirroring.
"""
import colorsys
import pathlib
import re
import sys

R = pathlib.Path(__file__).resolve().parents[3]
fails = []


def chk(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond:
        fails.append(name)


pane = (R / "apps/glass-settings/qml/PaneIcon.qml").read_text()
main = (R / "apps/glass-settings/qml/Main.qml").read_text()
hero = (R / "apps/glass-settings/qml/Team1ConnectPane.qml").read_text()
backend = (R / "apps/glass-settings/src/settingsbackend.cpp").read_text()
iconmap = (R / "apps/glass-ui/qml/IconMap.js").read_text()
glyphs_known = set(re.findall(r'"([a-z0-9-]+)":', iconmap))

# Parse the two identity maps out of PaneIcon.qml.
def parse_map(prop):
    m = re.search(prop + r": \(\{(.*?)\}\)", pane, re.S)
    if not m:
        m = re.search(prop + r": \{(.*?)\n    \}", pane, re.S)
    if not m:
        return {}
    return dict(re.findall(r'"([^"]+)":\s*"([^"]+)"', m.group(1)))


colours = parse_map("_colours") or parse_map("chip")
icons = parse_map("_glyphs") or parse_map("iconName")
chk("colour+glyph maps parsed (>=31)", len(colours) >= 31 and len(icons) >= 31)
chk("map keys identical", set(colours) == set(icons))
chk("every glyph exists in IconMap", set(icons.values()) <= glyphs_known)
chk("Software Update has own chip, not General alias",
    "Software Update" in colours
    and (colours.get("Software Update"), icons.get("Software Update"))
    != (colours.get("General"), icons.get("General")))
chk("no two panes share colour+glyph identity",
    len(set(zip(colours.values(), icons.values()))) == len(colours))
chk("Desktop & Dock != Apps glyph, Users != Family glyph",
    icons.get("Desktop & Dock") != icons.get("Apps")
    and icons.get("Users") != icons.get("Family"))


def lighter(hexc, f=1.18):
    r, g, b = [int(hexc[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    return colorsys.hls_to_rgb(h, min(1.0, l * f), s)


def lum(rgb):
    def lin(v):
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = rgb
    return 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b)


worst = min(((1.05 / (lum(lighter(c)) + 0.05), k)
             for k, c in colours.items()), default=(0, "?"))
chk(f"white glyph >=4.5:1 at gradient top (worst {worst[1]} "
    f"{worst[0]:.2f}:1)", worst[0] >= 4.5)
chk("glyph ink always white (no dark-ink flip)",
    'glyphInk: "white"' in pane and "#1c1c20" not in pane)

# F1 stable ids: backend identity untranslated, display localised.
chk("backend panes() returns untranslated ids",
    'QStringLiteral("Wi-Fi")' in backend
    and 'return {tr("Wi-Fi")' not in backend)
chk("backend paneGroups() returns untranslated ids",
    'group(QString(), {tr(' not in backend)
chk("Main displayName localises labels via qsTr",
    'qsTr("Wi-Fi")' in main and 'qsTr("General")' in main
    and 'qsTr("Advanced")' in main)
chk("unknown pane id warns, never silent gear",
    "console.warn" in pane and "unknown pane" in pane)

# F2/F9 states wired from callers.
chk("selected state input + ring treatment",
    "property bool selected" in pane and "selected:" in main)
chk("inactive/disabled muting inputs",
    "property bool windowActive" in pane
    and "property bool chipEnabled" in pane
    and "windowActive: win.active" in main)
chk("inactive selection greys (mac grammar)",
    "win.active ? Theme.accent" in main)

# F4 RT/IC, F5 AT, F6 size, F7 AA, F10 weight/maps/RTL.
chk("RT flattens gradient, IC strengthens border",
    "Theme.reduceTransparency" in pane
    and "Theme.increaseContrast" in pane
    and "Theme.edgesOn" in pane)
chk("decorative chip AT-ignored (root + glyph)",
    pane.count("Accessible.ignored: true") >= 2)
chk("one clamped size input, token radius, proportional strip",
    "Math.max(16" in pane and "Theme.sidebarChipRadius" in pane
    and "anchors.leftMargin: 6" not in pane)
chk("hero uses chipSize, no width/height/radius override",
    "chipSize: 38" in hero and "width: 38; height: 38" not in hero)
chk("antialiasing on chip + specular",
    pane.count("antialiasing: true") >= 2)
chk("no fill-weight fiction, maps hoisted readonly",
    'weight: "fill"' not in pane
    and "readonly property var _colours" in pane
    and "readonly property var _glyphs" in pane)
chk("RTL mirroring on sidebar + search columns",
    main.count("LayoutMirroring.enabled") >= 2
    and "Qt.RightToLeft" in main)
chk("Software Update row uses its own chip id",
    'PaneIcon { pane: "Software Update"' in main)

print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
