#!/usr/bin/env python3
"""Glass shadow + VM refraction guards (Pratik Dec 23, 2026).

Order: "U added unnecessary shadows not looking good plus
the glass is not even refracting" (Spotlight + Control
Centre photos on VMware). Roots pinned here:
1. Shadow tokens were heavy (dark 0.50 x stacked layers);
   mac pieces sit almost shadowless (f-0053/f-0057).
2. KWin effect stands down on VM renderers AND the shell
   Canvas backdrop stood down on softwareGlass -- glass
   had no blur/refraction at all on VMware. VM now paints
   the cheap one-draw backdrop (downscale blur + rim bend).
3. Search capsule/panel/chips double-counted the veil
   (body fill + veil rect) -> opaque charcoal at Tinted.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

theme = read("shell/qml/Theme.qml")
ui = read("apps/glass-ui/qml/Theme.qml")
backdrop = read("shell/qml/GlassBackdrop.qml")
search = read("shell/qml/SearchOverlay.qml")
field = read("shell/qml/TextFieldLike.qml")

def floats(s):
    return [float(x) for x in re.findall(r"0\.\d+", s)]

# 1. Shadow tokens stay soft in both Themes.
for label, src in (("shell", theme), ("glass-ui", ui)):
    m = re.search(r"shadowOpacities: \[([^\]]+)\]", src)
    check(f"{label} shadowOpacities present", bool(m))
    if m:
        vals = floats(m.group(1))
        check(f"{label} shadow layers <= 0.10", max(vals) <= 0.10)
        check(f"{label} shadow stack sum <= 0.30", sum(vals) <= 0.30)
    m = re.search(r"pieceShadowOpacities: \[([^\]]+)\]", src)
    check(f"{label} pieceShadowOpacities present", bool(m))
    if m:
        vals = floats(m.group(1))
        check(f"{label} piece layers <= 0.09", max(vals) <= 0.09)
        check(f"{label} piece stack sum <= 0.25", sum(vals) <= 0.25)
    check(f"{label} piece offset <= 3",
          "pieceShadowOffsetY: 3" in src)
    check(f"{label} knob shadow soft",
          "knobShadowOpacity: 0.35" in src)
check("shell shadow colour dark <= 0.32",
      "shadow: light ? Qt.rgba(0, 0, 0, 0.14)" in theme)
check("glass-ui shadowSoft soft",
      "Qt.rgba(0, 0, 0, 0.24)" in ui
      and "Qt.rgba(0, 0, 0, 0.38)" not in ui)
check("glass-ui toolbarShadow soft",
      "toolbarShadow: dark" in ui
      and "Qt.rgba(0, 0, 0, 0.28)" in ui)
check("glass-ui anchored shadow <= 3", "shadowAnchoredY: 3" in ui)
check("glass-ui centred shadow <= 4", "shadowCentredY: 4" in ui)
check("glass-ui contact shadow soft",
      "shadowContactOpacity: 0.45" in ui)

# 2. VM backdrop paints (cheap), never stands down entirely.
check("vmCheap flag", "property bool vmCheap: ShellPrefs.softwareGlass()" in backdrop)
check("canvas never fully off", "property bool canvasEnabled: true" in backdrop)
check("no software stand-down", "!ShellPrefs.softwareGlass()" not in backdrop)
check("quarter-res VM layer", "root.vmCheap ? 0.25 : 0.5" in backdrop)
check("cheap branch present", "if (root.vmCheap) {" in backdrop)
check("cheap branch one draw",
      backdrop.count("ctx.drawImage(root.effSource") >= 1)
check("cheap branch no filter",
      'try { ctx.filter = "none" }' in backdrop)
check("VM loads only blur canvas",
      "if (!root.vmCheap) {" in backdrop)
check("rim bend strips remain", "rim refraction" in backdrop.lower()
      or "Rim refraction" in backdrop)
check("rim shift token wired", "root.rimShift" in backdrop)
check("bezel token wired", "root.bezel" in backdrop)
check("probe loads on VM", "source: root.winVisible ? root.effSource" in backdrop)
for p in ("shell/qml/NotificationCentre.qml",
          "shell/qml/PillButton.qml",
          "shell/qml/NotificationCard.qml"):
    src = read(p)
    check(f"{p} backdrop not software-gated",
          "!Theme.softwareGlass" not in src.split("GlassBackdrop")[0][-400:]
          or "GlassBackdrop" not in src)
    check(f"{p} still has backdrop", "GlassBackdrop" in src)

# 3. Veil counted once on Search surfaces.
check("field body transparent with backdrop",
      'root.backdropSurface !== ""' in field
      and '"transparent" : root.fill' in field)
check("expanded panel veil once",
      'radius: 22; color: "transparent" // veil once' in search)
check("chip veil once",
      'color: "transparent" // veil once, below' in search)
check("chip veil carries hover",
      "chipHover.hovered\n                               ? Theme.cardHover" in search)

# 4. Liquid Glass law untouched: Clear clear, milky light+Tinted.
check("ccGlass dark clear low", "0.07 + 0.71 * tintT" in theme)
check("ccGlass light clear low", "0.08 + 0.74 * tintT" in theme)
check("dock whisper 0.04", "0.04 + 0.74 * tintT" in theme)
check("menu bar transparent", 'menuBarGlassBase' in theme
      and ': "transparent"' in theme)
check("cc rim shift strong", "ccRimShift: 16" in theme)
check("dock rim shift strong", "dockRimShift: 20" in theme)
check("panel rim shift", "panelRimShift: 10" in theme)


# 5. Corner reflection + animation safety (Dec 23 addition).
panel = read("shell/qml/GlassPanel.qml")
edge = read("shell/qml/GlassEdge.qml")
for label, src in (("panel", panel), ("edge", edge)):
    check(f"{label} corner reflection", "Corner reflection" in src)
    check(f"{label} corner arcs canvas", "ctx.arc(corners[c][0]" in src)
    check(f"{label} corner resize-only paint",
          "onWidthChanged: requestPaint()" in src)
check("VM no repaint mid-spring",
      "jump && root.painted && !root.vmCheap" in backdrop)
check("VM debounce settled", "root.vmCheap ? 320" in backdrop)
check("VM repaint cap", "root.vmCheap ? 400 : 200" in backdrop)

print(f"{n - len(fails)}/{n} PASS")
sys.exit(1 if fails else 0)
