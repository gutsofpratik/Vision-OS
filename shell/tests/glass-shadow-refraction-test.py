#!/usr/bin/env python3
"""Glass shadow + VM refraction guards (Dec 23 + Dec 24, 2026).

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

# 1. NO glass shadow (Pratik Dec 24: "control panel me
# shadows hatane bole the or bhi jagah random shadows bole
# the hatane"; Dec 23 softening was not enough). Mac truth:
# f-0057 CC, f-0053 Spotlight, f-0010 Dock, f-0208 Launcher
# all shadowless. Only app-window KDecoration shadow and a
# reduced knob whisper remain.
for label, src in (("shell", theme), ("glass-ui", ui)):
    check(f"{label} shadowOpacities empty",
          "shadowOpacities: []" in src)
    check(f"{label} pieceShadowOpacities empty",
          "pieceShadowOpacities: []" in src)
    check(f"{label} no nonzero shadow stack",
          "shadowOpacities: [0" not in src
          and "pieceShadowOpacities: [0" not in src)
    check(f"{label} knob whisper only",
          "knobShadowOpacity: 0.12" in src)
check("shell shadow transparent",
      'readonly property color shadow: "transparent"' in theme)
check("glass-ui shadowSoft transparent",
      'readonly property color shadowSoft: "transparent"' in ui)
check("glass-ui toolbarShadow transparent",
      'readonly property color toolbarShadow: "transparent"' in ui)
check("glass-ui anchored shadow 0", "shadowAnchoredY: 0" in ui)
check("glass-ui centred shadow 0", "shadowCentredY: 0" in ui)
check("glass-ui contact shadow 0",
      "shadowContactY: 0" in ui
      and "shadowContactOpacity: 0" in ui)
# Shared components carry no shadow rects/stacks at all.
shared = {
    "shell/qml/GlassPanel.qml": ("Theme.shadowOpacities[", "Theme.shadow;"),
    "shell/qml/ControlCentre.qml": ("modelData * 0.32", "color: Theme.pieceShadow"),
    "shell/qml/SystemDialog.qml": ("color: Theme.shadow;",),
    "shell/qml/PillButton.qml": ("Theme.pieceShadow",),
    "shell/qml/TextFieldLike.qml": ("Theme.pieceShadow",),
    "shell/qml/Dock.qml": ("Theme.pieceShadow", "Qt.rgba(0, 0, 0, 0.10)",
                           "Qt.rgba(0, 0, 0, 0.14)"),
    "apps/glass-ui/qml/GlassContextMenu.qml": ("Theme.shadowOpacities", "Theme.shadowSoft"),
    "apps/glass-ui/qml/GlassDialog.qml": ("Theme.shadowSoft",),
    "apps/glass-ui/qml/GlassSheet.qml": ("Theme.shadowSoft",),
    "apps/glass-ui/qml/GlassPopover.qml": ("Theme.shadowSoft",),
    "apps/glass-ui/qml/GlassTooltip.qml": ("Theme.shadowSoft", "shadowContact"),
    "apps/glass-ui/qml/GlassSlider.qml": ("shadowContact",),
    "apps/glass-ui/qml/GlassGroup.qml": ("Theme.toolbarShadow",),
    "apps/glass-ui/qml/GlassButton.qml": ("Theme.toolbarShadow",),
    "apps/glass-ui/qml/GlassCapsule.qml": ("Theme.toolbarShadow",),
}
for path, banned in shared.items():
    src = read(path)
    for tok in banned:
        check(f"{path} no {tok}", tok not in src)
# Inline piece strips survive only as empty-Repeater shells:
# their model is the empty token above (zero rects created).
for path in ("shell/qml/SearchOverlay.qml",
             "shell/qml/Launcher.qml",
             "shell/qml/NotificationCard.qml",
             "shell/qml/NotificationCentre.qml",
             "shell/qml/WidgetsPanel.qml",
             "shell/qml/StageStrip.qml"):
    check(f"{path} strip model is empty token",
          "model: Theme.pieceShadowOpacities" in read(path))
# The one kept shadow: app-window KDecoration soft shadow.
deco = read("shell/decoration/visionglassdecoration.cpp")
check("window decoration shadow kept",
      "DecorationShadow" in deco and "peak = active ? 0.34" in deco)
check("glass slab shader shadow off",
      "property real shadowAmt: 0" in read("apps/glass-ui/qml/GlassSlab.qml"))

# 2. VM backdrop stands down (gen738 expose root supersedes
# Dec 23 VM refraction: hidden-panel Canvases all paint in the
# first visible sync, CC never painted, cursor froze; veil is
# the VM material, hardware recipe unchanged below).
check("vmCheap flag", "property bool vmCheap: ShellPrefs.softwareGlass()" in backdrop)
check("canvas off on VM", "property bool canvasEnabled: !root.vmCheap" in backdrop)
check("half-res VM layer", "root.vmCheap ? 0.5 : 0.5" in backdrop or "layerScale: 0.5" in backdrop)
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
# Dec 26 blur-delay gate: probe decode is resident from
# creation (login pre-warm), not restarted on show.
check("probe gated off on VM (gen738 stand-down)",
      'source: root.canvasEnabled ? root.effSource : ""' in backdrop)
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
      'radius: 22; color: "transparent"' in search and "color: win.searchVeil" in search)
check("chip veil once",
      'color: "transparent" // veil once, below' in search)
check("chip veil carries hover",
      "chipHover.hovered ? Theme.cardHover" in search)

# 4. Liquid Glass law untouched: Clear clear, milky light+Tinted.
check("ccGlass dark clear low", "0.07 + 0.71 * tintT" in theme)
check("ccGlass light clear low", "0.08 + 0.74 * tintT" in theme)
check("dock whisper 0.04", "0.04 + 0.74 * tintT" in theme)
check("menu bar transparent", 'menuBarGlassBase' in theme
      and ': "transparent"' in theme)
check("cc rim shift strong", "ccRimShift: 16" in theme)
check("dock rim shift strong", "dockRimShift: 20" in theme)
check("panel rim shift", "panelRimShift: 16" in theme)


# 5. NO painted fake rim / sweep (Dec 26, Pratik photo:
# white corner arcs + blue line moving on hover = "fake
# forced refraction border... remove this and try to make
# it real"). Corner bend is diagonal backdrop sampling;
# hover is magnification/position only.
panel = read("shell/qml/GlassPanel.qml")
edge = read("shell/qml/GlassEdge.qml")
for label, src in (("panel", panel), ("edge", edge)):
    check(f"{label} no corner reflection canvas",
          "ctx.arc(corners[c][0]" not in src
          and "Corner reflection" not in src)
check("backdrop no specular stroke",
      "rimGrad" not in backdrop and "ctx.stroke" not in backdrop)
check("backdrop no chromatic fringe",
      "Chromatic fringe" not in backdrop)
check("backdrop diagonal corner sampling",
      "Corner refraction (Dec 26, real not painted)" in backdrop
      and "cshift" in backdrop)
check("shell specular token transparent",
      'specular: "transparent"' in theme)
check("glass-ui specular token transparent",
      'specular: "transparent"' in ui)
check("no contour glow in search",
      "GlassContourGlow" not in search)
check("no launcher blue sweep",
      "glowPos" not in read("shell/qml/Launcher.qml"))
check("kwin specular forced off",
      "p.specular = 0.0f;" in read(
          "effects/kwin-glass/src/glassparams.h"))
check("VM no repaint mid-spring",
      "jump && root.painted && !root.vmCheap" in backdrop)
# Batch1122 F9: halved so press/drag samples track the pill.
check("VM debounce settled", "root.vmCheap ? 160" in backdrop)
check("VM repaint cap", "root.vmCheap ? 200 : 100" in backdrop)

# 6. Dec 24 mac refraction integration: saturation enriches,
# VM half-res + rim profile. (Dec 26: specular bright check
# replaced by the transparent-token checks above.)
check("dock saturation enriches", "dockSaturation: 1.18" in theme)
check("panel saturation enriches", "panelSaturation: 1.24" in theme)
check("cc saturation enriches", "ccSaturation: 1.22" in theme)
check("panel sigma clear", "panelBlurSigma: 3.6" in theme)
check("cc sigma clear", "ccBlurSigma: 3.2" in theme)
check("panel rim exponent", "panelRimExponent: 1.6" in theme)
check("shadow transparent", 'shadow: "transparent"' in theme)
check("shadow stacks empty", "shadowOpacities: []" in theme
      and "pieceShadowOpacities: []" in theme)
check("vm saturation kept", 'ctx.filter = "none"' not in backdrop.split("if (root.vmCheap)")[1].split("return")[0] if "if (root.vmCheap)" in backdrop else False)

print(f"{n - len(fails)}/{n} PASS")
sys.exit(1 if fails else 0)
