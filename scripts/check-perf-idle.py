#!/usr/bin/env python3
"""Perf guards (Dec 23 2026, Pratik: why crashing/lagging, open fast).

Structural guards for the idle-spin + open-time fixes:
- KWin glass effect stands down on non-OpenGL compositing and
  lavapipe, detects renderer on first prePaintScreen, and does
  not register repaint expansion before renderer is known-good.
- Shell idle: sharing probe 5-min cadence while empty, panel
  background timer skips CC-only slices, presentWatch does not
  force fullscreen wallpaper frames.
- App open: Clock/Reminders blocking D-Bus, About sysinfo
  sweep, Weather tile prune all deferred past first paint.
No hard RAM caps anywhere (Pratik Dec 23 correction).
"""
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PASS = 0
FAIL = []


def check(name, cond):
    global PASS
    if cond:
        PASS += 1
    else:
        FAIL.append(name)
        print(f"FAIL: {name}")


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


eff = read("effects/kwin-glass/src/glasseffect.cpp")
check("isActive gates non-OpenGL", "if (!effects || !effects->isOpenGLCompositing())\n        return false;" in eff)
check("ensureShaders latches stand-down non-OpenGL", "Software/QPainter compositing: glass can never" in eff)
check("lavapipe denylisted", '"lavapipe"' in eff)
for r in ["llvmpipe", "softpipe", "swrast", "swiftshader", "vmwgfx",
          "svga", "virgl", "bochs", "qemu", "software"]:
    check(f"renderer denylist {r}", f'"{r}"' in eff)
check("prePaintScreen detects renderer", "if (!m_shadersLoaded && !m_shadersFailed)\n        ensureShaders();" in eff)
check("registration deferred until known-good",
      "Renderer not yet known-good" in eff)
check("registration dropped on shader failure",
      "if (m_vmRenderer || m_shadersFailed)" in eff)
check("no timer in effect", "QTimer" not in eff)

notif = read("shell/src/notificationserver.cpp")
check("sharing probe 5min empty", "? 300000 : 60000" in notif)
check("sharing probe gated on empty", "m_items.isEmpty() && m_bannerIds.isEmpty()" in notif)

sysc = read("shell/src/systemcontroller.cpp")
panel = sysc.split("m_panelTimer,&QTimer::timeout")[1].split("m_panelTimer.setTimerType")[0]
check("panel timer skips wifi list", "refreshWifiNetworks" not in panel)
check("panel timer skips BT devices", "refreshBluetoothDevices" not in panel)
check("panel timer keeps wifi slice", "refreshWifi()" in panel)
check("panel timer keeps bt slice", "refreshBluetooth()" in panel)
check("panel timer keeps volume slice", "refreshVolume()" in panel)
check("panel timer 60s coarse", "m_panelTimer.start(60000)" in sysc)

main = read("shell/src/main.cpp")
check("presentWatch no wallpaper frame",
      main.count("wallpaperWindow->update()") == 1)  # Remap branch only
check("presentWatch menubar proof kept", "menubarWindow->update()" in main)

clock = read("apps/glass-clock/src/backend.cpp")
check("clock daemon check deferred",
      "QTimer::singleShot(0, this,\n                       &ClockBackend::refreshDaemonStatus)" in clock)
check("clock ctor no sync daemon check",
      "ClockBackend::ClockBackend(QObject* parent) : QObject(parent) {\n    refreshDaemonStatus();" not in clock)

rem = read("apps/glass-reminders/qml/Main.qml")
check("reminders daemon check callLater", "Qt.callLater(function() {" in rem)

about = read("apps/glass-about/src/backend.cpp")
check("about sweep deferred", "QTimer::singleShot(0, this, &AboutBackend::refresh)" in about)

weather = read("apps/glass-weather/src/backend.cpp")
check("weather prune deferred idle",
      "QTimer::singleShot(5000, this," in weather)
check("weather ctor no sync prune", "    load();\n    pruneMapCache();" not in weather)

# No hard RAM caps introduced by this lane.
for rel in ["effects/kwin-glass/src/glasseffect.cpp",
            "shell/src/notificationserver.cpp",
            "shell/src/systemcontroller.cpp", "shell/src/main.cpp"]:
    src = read(rel)
    check(f"no RLIMIT_AS in {rel}", "RLIMIT_AS" not in src)
    check(f"no MemoryMax in {rel}", "MemoryMax" not in src)

for pkg in ["glass-shell", "kwin-effect-glass", "glass-clock",
            "glass-weather", "glass-about", "glass-reminders"]:
    check(f"pkgrel present {pkg}", "pkgrel=" in read(f"packaging/{pkg}/PKGBUILD"))

print(f"perf-idle guards: {PASS} PASS, {len(FAIL)} FAIL")
sys.exit(1 if FAIL else 0)
