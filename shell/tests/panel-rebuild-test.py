#!/usr/bin/env python3
"""Panel guards. Dec 22 rebuild (PanelHost Loader) never
presented in VM (gen659.1: state toggled, no surface), so
Dec 23: PERSISTENT panels in Main.qml like Dock/MenuBar,
no Loader in panel path, no prewarm, no input mask, no
per-panel dismiss/focus layers, no KWin-effect rect
publishing from panels, central outside-click race guard,
disabled menu rows faded + inert, file diagnostic log."""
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

check("PanelHost deleted",
      not (ROOT / "shell/qml/PanelHost.qml").exists())
main = read("shell/qml/Main.qml")
for name in PANELS:
    check(f"main persistent {name}", f"{name} {{" in main)
check("main no PanelHost", "PanelHost {" not in main)
check("main central outside-click",
      'ShellState.closePanel(id, "outside")' in main)
check("main panel log lines",
      "panel toggle openPanel=" in main
      and "first-frame" in main)
check("main no panel loaders latch", "item !== null" not in main)
check("main no prewarm", "prewarmTimer" not in main
      and "prewarm:" not in main)
check("main invisible-lock watchdog locked-only",
      "running: ShellState.locked" in main)
check("main QA opens via showPanel", "ShellState.showPanel(" in main)

state = read("shell/qml/ShellState.qml")
check("state one openPanel", 'readonly property string openPanel' in state)
check("state togglePanel", "function togglePanel(id)" in state)
check("state closePanel reason",
      "function closePanel(id, reason)" in state)
check("state outside race guard", "_outsideClosedMs" in state
      and "< 350" in state)
check("state locked refuses open",
      "if (_locked || !isKnownPanel(id)) return false" in state)
check("state lock closes panels",
      "on_LockedChanged: if (_locked) {" in state and "closeOverlays()" in state)
for prop in ("searchOpen", "launcherOpen", "controlCentreOpen",
             "notificationsOpen", "widgetsOpen",
             "accessibilityOpen"):
    check(f"state readonly {prop}",
          f"readonly property bool {prop}" in state)

for name, pid in PANELS.items():
    s = read(f"shell/qml/{name}.qml")
    # Gen745 paint-arch: panels incubate after first core
    # frame; visible gates on open + surfaceReady (set
    # after SurfaceHost.configure), never an entered gate.
    check(f"{name} persistent visible gate",
          ("visible: open" in s
           or "visible: (open || closing) && surfaceReady" in s)
          and "entered && open" not in s)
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
# Input mask is Dock-grown-band only (context-dismiss audit
# Dec 23): setInputRects exists, panels never call it.
check("surfacehost dock-only input mask",
      "setInputRects" in surf and "applyInputMask" not in surf)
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
check("backdrop VM stand-down (gen738 expose root)",
      "vmCheap" in bd and "canvasEnabled: !root.vmCheap" in bd)
check("backdrop release on hide", "releaseImages" in bd)

menu = read("shell/qml/MenuBar.qml")
check("menu no prewarm", "prewarmTimer" not in menu)
# 3da2dea deleted MenuBar confirmAction but left its
# onConfirmActionChanged handler: QML load failed, shell
# crash-looped rc=1 on gen725.1 (VM proof Dec 23).
check("menu no orphan confirmAction handler",
      "confirmAction" not in menu)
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
check("cmake no PanelHost", "PanelHost" not in cmake)

# gen664 panel gate: VM opacity-1 paint, NC plate, Dock
# imperative shown booleans, rect unchanged-stop.
for name in ("NotificationCentre", "Launcher",
             "WidgetsPanel", "AccessibilityPanel"):
    s2 = read(f"shell/qml/{name}.qml")
    check(f"{name} VM opacity 1",
          "Theme.softwareGlass ? 1" in s2)
    check(f"{name} no VM opacity behavior",
          "Behavior on opacity { enabled: !Theme.softwareGlass"
          in s2)
nc = read("shell/qml/NotificationCentre.qml")
check("NC real plate", 'backdropSurface: "notifications"' in nc
      and "material: false" not in nc)
check("NC per-card backdrop paints on VM (cheap)",
      "active: !Theme.reduceTransparency" in nc)
check("launcher deferred prepare",
      "prepareTimer" in read("shell/qml/Launcher.qml")
      and "onOpenChanged: { if (win.open) win.prepare()" not in
      read("shell/qml/Launcher.qml"))
check("launcher lazy icons",
      "iconsReady" in read("shell/qml/Launcher.qml")
      and "cacheBuffer: 0" in read("shell/qml/Launcher.qml"))
check("dock imperative shown",
      "visible: win.contextShown" in dock
      and "visible: win.stackShown" in dock
      and "contextPanel.opacity" not in dock
      and "stackPanel.opacity" not in dock)
for name in ("Dock", "MenuBar", "BannerToasts", "StageStrip"):
    check(f"{name} rect unchanged-stop",
          "_rectUnchanged" in read(f"shell/qml/{name}.qml")
          and "_lastRectKey" in read(f"shell/qml/{name}.qml"))

# Spotlight proper menu (Dec 23, video f-0049..f-0056):
# first-run onboarding card, Cmd+1..4 locations, "/" filter,
# Up history, mode header, Applications grid.
search = read("shell/qml/SearchOverlay.qml")
for pin in ("Browse More Locations", "Run Actions and Shortcuts",
            "Filter and Find Recent Searches", "Continue",
            'ShellPrefs.setString("search/intro-seen", "1")',
            '"search/intro-seen"', "function dismissIntro()",
            "function setMode(m)", "win.locations[index].mode",
            'q.indexOf("/") === 0', '"location"',
            "win.searchHistory()", "historyIndex",
            "win.modeGlyph(win.mode)", "win.modeName(win.mode)",
            "appsGrid", "categoryNames", "downloadRows()",
            "Spotlight searches this device"):
    check(f"spotlight pin {pin[:34]}", pin in search)
check("spotlight no literal chip prefix",
      'prefix: "a: "' not in search
      and "chip.modelData.prefix" not in search)
check("spotlight no Apple privacy copy",
      "System Settings" not in search
      and "send" not in search.split("Spotlight searches")[1][:120])
check("spotlight grouped order",
      search.index("win.appResults(t, 6)")
      < search.index("win.fileResults(t, 4)")
      < search.index("win.actionResults(t, 3, false)")
      < search.index("win.clipboardResults(t, 3)"))
field = read("shell/qml/TextFieldLike.qml")
check("field mode glyph", "glyphName" in field)
# Glass + animation (Pratik VMware photo/order Dec 23):
# single-count clear veil, soft shadow, motion gates on
# user Reduce Motion only, reverse close stays mapped.
for pin in ("searchVeil", "Theme.reduceMotionUser",
            "win.motionOff", "closeTimer", "modeFade",
            "opacity: modelData * 0.45"):
    check(f"spotlight glass/motion {pin[:28]}", pin in search)
check("search veil not double glass",
      "color: Theme.glass" not in search)
check("field veil counted once",
      'root.backdropSurface !== ""' in field)
theme = read("shell/qml/Theme.qml")
main_qml = read("shell/qml/Main.qml")
check("theme reduceMotionUser", "reduceMotionUser" in theme
      and "Theme.reduceMotionUser = asBool" in main_qml)
check("main search reverse close",
      'id !== "search"' in main_qml)

print(f"{n} checks, {len(fails)} failure(s)")
sys.exit(1 if fails else 0)
