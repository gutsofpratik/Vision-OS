#!/usr/bin/env python3
"""Panel system rebuild guards (Pratik Dec 22 2026 19:28 IST:
"pura hata ke phirse banao"). Pins the new architecture and
the deletions: ONE PanelHost, on-demand create/destroy, no
prewarm, no input mask, no per-panel dismiss/focus layers,
no KWin-effect rect publishing from panels, no backdrop
heartbeat stand-down for panels, central outside-click race
guard, disabled menu rows faded + inert."""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

PANELS = {
    "SearchOverlay": "search", "Launcher": "launcher",
    "ControlCentre": "controlcentre",
    "NotificationCentre": "notifications",
    "WidgetsPanel": "widgets",
    "AccessibilityPanel": "accessibility",
}

host = read("shell/qml/PanelHost.qml")
check("host creates on demand only", "active: host.open" in host)
check("host synchronous create", "asynchronous: false" in host)
check("host configures before map",
      host.index("SurfaceHost.configure(item)")
      < host.index("item.entered = true"))
check("host activates once", host.count("requestActivate()") == 1)
check("host outside-click central",
      'ShellState.closePanel(host.panelId, "outside")' in host)
check("host never-active guard", "_wasActive" in host)
check("host latency logged", "panel-open " in host
      and "first-frame" in host)
check("host no prewarm", "prewarmTimer" not in host)
check("host no dismiss timer", "dismissTimer" not in host)

main = read("shell/qml/Main.qml")
for pid in PANELS.values():
    check(f"main hosts {pid}",
          f'panelId: "{pid}"' in main)
check("main six PanelHosts", main.count("PanelHost {") == 6)
check("main no panel loaders latch", "item !== null" not in main)
check("main no prewarm", "prewarmTimer" not in main
      and "prewarm:" not in main)
check("main invisible-lock watchdog locked-only",
      "running: ShellState.locked" in main)
check("main QA opens via showPanel", "ShellState.showPanel(" in main)

state = read("shell/qml/ShellState.qml")
check("state one openPanel", 'property string openPanel: ""' in state)
check("state togglePanel", "function togglePanel(id)" in state)
check("state closePanel reason",
      "function closePanel(id, reason)" in state)
check("state outside race guard", "_outsideClosedMs" in state
      and "< 350" in state)
check("state locked refuses open",
      "function showPanel(id) { if (!locked)" in state)
check("state lock closes panels",
      "onLockedChanged: if (locked) { closeOverlays()" in state)
for prop in ("searchOpen", "launcherOpen", "controlCentreOpen",
             "notificationsOpen", "widgetsOpen",
             "accessibilityOpen"):
    check(f"state readonly {prop}",
          f"readonly property bool {prop}" in state)

for name, pid in PANELS.items():
    s = read(f"shell/qml/{name}.qml")
    check(f"{name} entered gate", "property bool entered: false" in s
          and "visible: entered && open" in s)
    check(f"{name} no surfaceConfigured",
          "surfaceConfigured" not in s)
    check(f"{name} no dismiss layer", "dismissTimer" not in s
          and "_focusRetries" not in s and "_wasActive" not in s)
    check(f"{name} no rect publishing",
          "publishGlassRects" not in s and "trackRects" not in s
          and "rectTimer" not in s and "pillTimer" not in s)
    check(f"{name} no prewarm", "prewarmTimer" not in s)
    check(f"{name} click-away closes",
          f'ShellState.closePanel("{pid}")' in s
          or "ShellState.closeOverlays()" in s)
    check(f"{name} Esc shortcut", '"Escape"' in s
          or "onEscapePressed" in s)

surf = read("shell/src/surfacehost.cpp")
check("surfacehost no input mask", "setMask" not in surf
      and "inputMask" not in surf and "applyInputMask" not in surf)
check("surfacehost no surfaceConfigured",
      "surfaceConfigured" not in surf)
check("surfacehost panels overlay",
      'name == QLatin1String("search")' in surf
      and "LayerOverlay" in surf)
check("surfacehost menu keyboard kept",
      "watchMenuKeyboard" in surf)
surfaces = read("shell/src/surfaces.h")
check("surfaces no inputMaskTopInset",
      "inputMaskTopInset" not in surfaces)
check("surfaces panel keyboard ondemand",
      "KeyboardMode::OnDemand" in surfaces)

bd = read("shell/qml/GlassBackdrop.qml")
check("backdrop panels ignore effect heartbeat",
      "coreSurface" in bd and "glassEffectActive" in bd)
check("backdrop no 1.5s poll", "interval: 1500" not in bd)
check("backdrop canvas software gate kept",
      "!ShellPrefs.softwareGlass()" in bd)
check("backdrop release on hide", "releaseImages" in bd)

menu = read("shell/qml/MenuBar.qml")
check("menu no prewarm", "prewarmTimer" not in menu)
check("menu disabled faded",
      menu.count("Theme.menuDisabledOpacity") >= 2)
dock = read("shell/qml/Dock.qml")
check("dock no launch prewarm", "prewarmDockApps" not in dock)
check("dock context disabled faded",
      "Theme.menuDisabledOpacity" in dock)
apps_h = read("shell/src/appsmodel.h")
check("appsmodel no prewarmDockApps",
      "prewarmDockApps" not in apps_h)

cmake = read("shell/CMakeLists.txt")
check("cmake ships PanelHost", "qml/PanelHost.qml" in cmake)

print(f"{n} checks, {len(fails)} failure(s)")
sys.exit(1 if fails else 0)
