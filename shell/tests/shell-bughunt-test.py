#!/usr/bin/env python3
"""Shell bug-hunt guards (VM evidence Dec 22, gen638.1;
panel sections updated for the Dec 22 19:28 panel rebuild):
panel/menu click blacks screen + shell restarts, dead
Vision/CC/WiFi/clock clicks, RSS leak, greeter watchdog
firing every ~6 s after login. Static pins for the fixes:
watchdog stand-down, persistent panels (Dec 23),
async CC setters/network poll, NC/Widgets height cap,
WiFi icon -> CC wifi view, CC unavailable fade, no prewarm."""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

# 1. Greeter watchdog: session check first, Class=user any
# Type, timer stopped on graphical login, never after login.
wd = read("shell/data/systemd/glass-greeter-watchdog")
check("wd asks Class", "-p Class" in wd)
check("wd greeter class skipped", '"Class=greeter"' in wd)
check("wd user class stands down", '"Class=user"' in wd)
# Resident daemon (gen744): stands down per tick on
# login, never stops itself (logout must stay guarded).
check("wd never stops itself",
      "systemctl stop glass-greeter-watchdog" not in wd)
check("wd session check before greeter probe",
      wd.index("list-sessions") < wd.index("pgrep -u sddm"))
check("wd tty stands down (no stop in tty branch)",
      '*"Type=tty"*) return 0 ;;' in wd)

# 2. Panels persistent in Main.qml (Dec 23; Loader panels
# never mapped in VM); per-panel focus-retry /
# dismissTimer / surfaceConfigured layers are deleted.
panels = {
    "ControlCentre": "controlcentre",
    "NotificationCentre": "notifications",
    "WidgetsPanel": "widgets",
    "SearchOverlay": "search",
    "Launcher": "launcher",
    "AccessibilityPanel": "accessibility",
}
check("PanelHost deleted",
      not (ROOT / "shell/qml/PanelHost.qml").exists())
for name, pid in panels.items():
    s = read(f"shell/qml/{name}.qml")
    check(f"{name} persistent visible gate",
          "visible: open" in s and "entered && open" not in s)
    check(f"{name} old layers deleted",
          "surfaceConfigured" not in s
          and "dismissTimer" not in s
          and "_focusRetries" not in s)
    check(f"{name} click-away closes",
          f'ShellState.closePanel("{pid}")' in s
          or "ShellState.closeOverlays()" in s)
for name in ("SearchOverlay", "Launcher"):
    s = read(f"shell/qml/{name}.qml")
    check(f"{name} field focus on visible",
          "field.forceActiveFocus()" in s)

# 3. Async CC setters + network poll: no synchronous run()
# (waitForFinished) in setters or the network chain.
cpp = read("shell/src/systemcontroller.cpp")
hdr = read("shell/src/systemcontroller.h")
check("setterFailed signal", "void setterFailed" in hdr)
check("net busy guard", "m_netBusy" in hdr and "m_netBusy" in cpp)
for fn in ("setWifi", "setBluetooth", "setVolume",
           "setMuted", "setBrightness", "refreshNetwork",
           "checkKnownWifi"):
    i = cpp.index(f"SystemController::{fn}(")
    j = cpp.index("\n}\n", i)
    body = cpp[i:j]
    check(f"{fn} async (startAsync)", "startAsync" in body)
    check(f"{fn} no sync run()", "run(QStringLiteral" not in body)
check("startAsync defined", "static void startAsync" in cpp)
cc = read("shell/qml/ControlCentre.qml")
check("CC setterFailed wired", "onSetterFailed" in cc)
check("CC slider revert on failure",
      "brightSlider.revertToBackend()" in cc
      and "volSlider.revertToBackend()" in cc)
search = read("shell/qml/SearchOverlay.qml")
check("Search setterFailed wired", "onSetterFailed" in search)

# 4. NC/Widgets height cap by Screen.height.
for name, cap in (("NotificationCentre", 760),
                  ("WidgetsPanel", 720)):
    s = read(f"shell/qml/{name}.qml")
    check(f"{name} height capped",
          f"Math.min({cap}, Math.max(240, Screen.height - 48))"
          in s)

# 5. WiFi icon opens CC wifi view via pendingCcView.
state = read("shell/qml/ShellState.qml")
check("pendingCcView state", "property string pendingCcView" in state)
check("openControlCentre fn", "function openControlCentre" in state)
menu = read("shell/qml/MenuBar.qml")
check("wifi icon opens wifi view",
      menu.count('openControlCentre("wifi")') >= 3)
check("CC consumes pending view",
      "applyPendingView" in cc and "pendingCcView" in cc)
check("CC pending view consumed",
      "onPendingCcViewChanged" in cc)

# 6. CC unavailable opacity = menuDisabledOpacity.
check("CC circle unavailable fade",
      "circ.available ? 1.0 : Theme.menuDisabledOpacity" in cc)
check("CC tile unavailable fade",
      "tile.available ? 1.0 : Theme.menuDisabledOpacity" in cc)
slider = read("shell/qml/SliderLike.qml")
check("slider unavailable fade",
      "root.unavailable ? Theme.menuDisabledOpacity" in slider)
check("no stale 0.85/0.88 unavailable opacity",
      ": 0.85" not in cc and ": 0.88" not in cc)

# 7. No prewarm anywhere in the panel/menu/dock path.
for name in ("Main", "Dock", "MenuBar", "Launcher",
             "SearchOverlay"):
    s = read(f"shell/qml/{name}.qml")
    check(f"{name} no prewarm timer", "prewarmTimer" not in s
          and "prewarmDockApps" not in s)

# Packaging: pkgrel bumped + SRCINFO in sync.
pkg = read("packaging/glass-shell/PKGBUILD")
rel = re.search(r"^pkgrel=(\d+)", pkg, re.M)
check("pkgrel >= 218", rel is not None and int(rel.group(1)) >= 218)
srcinfo = read("packaging/glass-shell/.SRCINFO")
check("SRCINFO pkgrel sync",
      rel is not None and f"pkgrel = {rel.group(1)}" in srcinfo)


# 8. Panel rebuild state machine + transparency.
state8 = read("shell/qml/ShellState.qml")
check("state one openPanel", 'property string openPanel: ""' in state8)
check("state outside race guard", "_outsideClosedMs" in state8
      and "< 350" in state8)
check("main panel wasActive guard",
      "_panelWasActive" in read("shell/qml/Main.qml"))
menu = read("shell/qml/MenuBar.qml")
check("menubar wasActive guard", "_menuWasActive" in menu
      and "_menuOpenedAtMs" in menu)
check("menubar scrim near-zero", "0.06 : 0.03" in menu
      and "0.22 : 0.08" not in menu)
dock = read("shell/qml/Dock.qml")
check("dock ctx wasActive guard", "_ctxWasActive" in dock)
check("dock fallback whisper", "Qt.rgba(1, 1, 1, 0.08)" in dock
      and "0.30)" not in dock.split("Clear fallback")[1][:600])
check("dock single ctx handler",
      dock.count("onContextNameChanged:") == 1)
theme = read("shell/qml/Theme.qml")
check("plate Clear veil down", "0.14 + 0.64 * tintT" in theme
      and "0.16 + 0.60 * tintT" in theme)
check("strong Clear veil down", "0.24 + 0.64 * tintT" in theme)
check("backdrop debounce 160", "backdropDebounceMs: 160" in theme)
prefs = read("shell/src/shellprefs.h")
check("heartbeat freshness 2.5s", "< 2500" in prefs
      and "< 15000" not in prefs)
eff = read("effects/kwin-glass/src/glasseffect.cpp")
check("effect heartbeat 1s", "nowMs - lastMs >= 1000" in eff)
host_cpp = read("shell/src/surfacehost.cpp")
check("dock-only input mask", "setInputRects" in host_cpp
      and host_cpp.count("setMask") == 2)
# gen644 Lane B: effect stands down on VM/software GL (black
# capture + KWin hang, heartbeat stood Canvas down); backdrop
# first-paint stagger is always-on, not startup-only.
check("effect VM stand-down", "m_vmRenderer" in eff
      and "vmwgfx" in eff and "llvmpipe" in eff
      and "ensureShaders() && !m_vmRenderer" in eff)
check("backdrop stagger always", "_backdropSlotAtMs" in theme
      and "_backdropStaggerUntil" not in theme)
bd = read("shell/qml/GlassBackdrop.qml")
check("backdrop no poll", "interval: 1500" not in bd)
check("paint storm cap", "Paint-storm cap" in bd)
# Lane H gen647: Canvas backdrop gated off on software/VM
# graphics, loadImage visible-only + unload on hide, no
# panel prewarm there, idle polls cut.
check("softwareGlass gate", "softwareGlass" in prefs
      and "vmwgfx" in prefs and "bochs-drm" in prefs
      and "GLASS_CANVAS_BACKDROP" in prefs)
check("backdrop VM stand-down (gen738 expose root)",
      "vmCheap" in bd and "canvasEnabled: !root.vmCheap" in bd)
check("backdrop load visible-only", "function loadImages" in bd
      and "function releaseImages" in bd
      and "unloadImage" in bd)
main_qml = read("shell/qml/Main.qml")
check("main persistent panels", "PanelHost {" not in main_qml
      and "SearchOverlay {" in main_qml)
check("dock running poll 15s", "interval: 15000; repeat: true // Lane H" in dock)
main_cpp = read("shell/src/main.cpp")
check("software RHI on VM", 'qputenv("QT_QUICK_BACKEND", "software")' in main_cpp
      and "bochs-drm" in main_cpp)
check("reduce motion software",
      "ShellPrefs.softwareGlass()" in main_qml
      and "Theme.reduceMotion = Theme.reduceMotionUser" in main_qml
      and "Theme.reduceMotionUser = asBool" in main_qml)

print(f"{n} checks, {len(fails)} failure(s)")
sys.exit(1 if fails else 0)
