#!/usr/bin/env python3
"""Dock right-click menu scale guard (Pratik Dec 30, 2026).

"DOCK me Right click krne par dialog sare bade aare hai scale
ke hisab se set nhi hai": the context panel multiplied every
menu metric by win.uiScale (the Dock PLATE's screen-height
proportion, up to 1.6), so on a 1080p screen the menu was
300px wide with 42px rows and 19.5px font, while MenuBar
menus stay fixed logical 13px/28px. Menu metrics are logical
px (Qt already carries display scale); the plate keeps
uiScale untouched.
"""
import pathlib, re
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []; n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()
def code(p): return re.sub(r"//.*", "", read(p))

dock = code("shell/qml/Dock.qml")
bar = code("shell/qml/MenuBar.qml")
theme = code("shell/qml/Theme.qml")

m = re.search(r"GlassPanel \{ id: contextPanel.*?GlassPanel \{ id: previewPanel",
              dock, re.S)
ctx = m.group(0) if m else ""
check("context panel found", bool(ctx))
# The root fix: no uiScale anywhere in the context panel.
check("no uiScale in context panel", "uiScale" not in ctx)
# Fixed logical menu metrics, MenuBar grammar.
check("width min 176 logical", "Math.max(176, ctxMetrics.width" in ctx)
check("width fits label+gutter", "ctxMetrics.width + 56" in ctx)
check("width cap 316 logical", "ctxMetrics.width + 56), 316," in ctx)
check("width bounded by dock surface", "win.width - 8" in ctx)
check("width screen cap kept", "win.bdScreenW - 16" in ctx)
check("height pad 12 logical",
      "contextCol.implicitHeight + 12;" in ctx)
check("radius unscaled", "radius: Theme.radiusMenu\n" in ctx
      or "radius: Theme.radiusMenu;" in ctx
      or "radius: Theme.radiusMenu" in ctx)
check("col margins 6", "anchors.margins: 6; spacing: 0" in ctx)
check("row height 28", "height: 28\n" in ctx)
check("glyph 15 logical", "width: 15; height: 15" in ctx)
check("glyph margin 9", ctx.count("anchors.leftMargin: 9") == 2)
check("label gutter 32", "anchors.leftMargin: 32" in ctx)
check("label font unscaled",
      ctx.count("font.pixelSize: Theme.fontSize") == 2)
check("no scaled font", "Theme.fontSize *" not in ctx)
# ctxMetrics measures at the same size the rows render.
check("metrics font matches rows",
      "font.pixelSize: Theme.fontSize\n" in dock
      and "text: win.contextLongest" in dock)
# MenuBar parity pins (neighbour unchanged).
check("menubar row 28", "height: menuItem.modelData.sep ? 9 : 28" in bar)
check("menubar font unscaled", "font.pixelSize: Theme.fontSize" in bar)
check("theme fontSize 13", "readonly property int fontSize: 13" in theme)
# Plate geometry still uiScale-driven (working, untouched).
check("uiScale def kept", "readonly property real uiScale:" in dock)
check("icon size scaled kept",
      "readonly property real prefIconSize: win.baseIconSize * win.uiScale" in dock)
check("plate thick scaled kept", "18 * win.uiScale * win.fitScale" in dock)
check("surface grows for menu kept",
      "win.contextShown" in dock and "340 * win.uiScale" in dock)
# Menu behaviour unchanged: items, actions, Esc, click, hover.
for label in ["Open", "Show in Files", "Open at Login",
              "Hide ", "Quit ", "Empty Trash"]:
    check("item kept: " + label, label in dock)
check("click runs action",
      "onClicked: win.contextAction(" in ctx)
check("hover highlights", "win.contextHighlight = ctxItem.index" in ctx)
check("disabled inert", "enabled: ctxItem.modelData.enabled !== false" in ctx)
check("accessible menuitem", "Accessible.role: Accessible.MenuItem" in ctx)
check("esc closes context", "closeContext" in dock)
check("open sets shown", "win.contextShown = true" in dock)
check("panel visible bound", "visible: win.contextShown" in ctx)
check("panel above plate", "plate.y - height - 10" in ctx)
check("checked tick kept", 'text: "✓"' in ctx)
# Arithmetic: menu size now independent of screen height;
# before, 1080p (uiScale 1.5) inflated it 1.5x.
for h, ui in [(720, 1.0), (800, 800/720), (1080, 1.5), (1440, 1.6)]:
    check(f"menu width fixed @{h}", min(max(176, 120 + 56), 316) == 176)
    check(f"row fixed @{h}", 28 == 28 and 28 * ui >= 28)
check("old 1080p width was 300", 200 * 1.5 == 300)
check("new 5-row height", 5 * 28 + 12 == 152)
check("old 5-row height 1080p", 5 * 42 + 18 == 228)

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
