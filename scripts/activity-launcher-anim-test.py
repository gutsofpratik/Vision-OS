#!/usr/bin/env python3
"""Guards: Pratik Dec 23 Activity live, Launcher hover, dedupe, window motion."""
import pathlib, sys
R = pathlib.Path(__file__).resolve().parent.parent
def read(p): return (R/p).read_text()
checks = []
def ck(name, cond): checks.append((name, bool(cond)))
mon = read("apps/glass-monitor/qml/Main.qml"); be = read("apps/glass-monitor/src/backend.cpp")
lau = read("shell/qml/Launcher.qml"); apps = read("shell/src/appsmodel.cpp")
win = read("apps/glass-ui/qml/GlassWindow.qml"); kwin = read("profile/airootfs/etc/xdg/kwinrc")
ck("no sampling text qml", "sampling" not in mon.lower())
ck("no second sample", "second sample" not in mon.lower())
ck("no sampling rate", '"sampling' not in be)
ck("baseline primed", "Prime the delta baseline" in be and "refresh();\n}" in be)
ck("live timer", "refreshTimer" in mon and "interval: 2000" in mon)
ck("fast second refresh", "interval: 550" in mon)
for s in ["cpuHistory","graph.requestPaint","Mon.refresh()"]:
    ck(f"monitor {s}", s in mon)
ck("hover glow", "glowPos" in lau and "SequentialAnimation on glowPos" in lau)
ck("hover lift", "cellMouse.containsMouse" in lau and "1.07" in lau)
ck("no light tile", "|| Theme.light }" not in lau)
ck("chip hover anim", "Behavior on color" in lau)
ck("plate spring", "SpringAnimation" in lau)
for d in ["org.kde.konsole.desktop","org.kde.dolphin.desktop","org.kde.discover.desktop",
          "org.kde.plasma-systemmonitor.desktop","org.kde.kcalc.desktop",
          "org.kde.gwenview.desktop","org.kde.spectacle.desktop","org.kde.kate.desktop",
          "org.kde.ark.desktop","systemsettings.desktop","org.kde.kdeconnect.app.desktop"]:
    ck(f"dedupe {d}", d in apps)
ck("konsole fallback kept", '"konsole"' in apps)
for s in ["from: 0.96","duration: Theme.reduceMotion ? 0 : 220","Easing.OutQuint",
          "Easing.InQuint","0.82","minimiseWindow","closeWindow","reduceMotion"]:
    ck(f"window {s}", s in win)
for s in ["magiclampEnabled=true","scaleEnabled=true","fadeEnabled=true"]:
    ck(f"kwin {s}", s in kwin)
for pkg in ["glass-monitor","glass-shell","glass-ui"]:
    ck(f"pkgrel {pkg}", "pkgrel=" in read(f"packaging/{pkg}/PKGBUILD"))
for s in ["Theme.reduceMotion","dwellProgress","categoryNames","visibleEntries","launchEntry","grid.currentIndex"]:
    ck(f"launcher {s}", s in lau)
for s in ["cpuPercent","memPercent","diskReadRate","netRxRate","processCount","threadCount"]:
    ck(f"monitor live {s}", s in mon or s in be)
for p in ["apps/glass-monitor/src/backend.h","shell/qml/Dock.qml","apps/glass-terminal/data/org.glassos.Terminal.desktop"]:
    ck(f"exists {p}", (R/p).exists())
failed = [n for n,ok in checks if not ok]
print(f"{len(checks)-len(failed)}/{len(checks)} PASS")
for n in failed: print("FAIL", n)
sys.exit(1 if failed else 0)
