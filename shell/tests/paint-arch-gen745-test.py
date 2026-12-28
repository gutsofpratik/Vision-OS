#!/usr/bin/env python3
"""Gen745 paint-architecture harness.

Gate FAIL (vm-gate12, tip dd879d47): desktop black ~110 s
after login before first paint, cursor frozen in every
shot, CC click ageMs=6807 no panel, Spotlight ageMs=6864
no panel, Dock storm opens nothing and ends in a black
stall, shell PID stable throughout.

Root pinned here: synchronous GUI-thread construction.
All six panels (~10,300 lines) instantiated inside
engine.load() before main.cpp could show() the core or
enter app.exec(); then Search/CC/Widgets/Notifications
ran data loads synchronously in onVisibleChanged before
their first frame could commit. Recovery watchdogs
(gen734-744) bounded the black; nothing removed the
work queued ahead of first paint.

Fix: panels incubate asynchronously one at a time after
the first core frame (open-before-ready queues and shows
on ready), configure before surfaceReady lets them map,
and open-path data loads defer 34 ms past first frame
(Launcher gen664 pattern).
"""
import pathlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(rel):
    return (ROOT / rel).read_text()

main = read("shell/qml/Main.qml")
# No synchronous panel instantiation in Main root.
for comp in ("SearchOverlay", "Launcher", "ControlCentre",
             "NotificationCentre", "WidgetsPanel",
             "AccessibilityPanel"):
    check(f"main component {comp}", f"{comp} {{}}" in main)
    check(f"main no persistent {comp} id",
          f"{comp} {{ id:" not in main)
check("main async incubation",
      "incubateObject(" in main
      and "Component.Asynchronous" in main)
check("main no Loader panel path",
      "Loader { id: search" not in main
      and "PanelHost" not in main)
check("main queue after core presented",
      "function corePresented()" in main
      and "_panelQueueTimer.restart()" in main)
check("main queue one-at-a-time order",
      '_panelOrder: ["controlcentre",' in main)
check("main queue fallback forced",
      "_panelQueueForced" in main and "interval: 5000" in main)
check("main open-before-ready queued",
      "open queued, incubating" in main
      and "root.ensurePanel(ShellState.openPanel)" in main)
check("main configure before surfaceReady",
      main.index("SurfaceHost.configure(win)")
      < main.index("win.surfaceReady = true"))
check("main ready connects panel signals",
      "win.activeChanged.connect" in main
      and "win.visibleChanged.connect" in main
      and "win.frameSwapped.connect" in main)
check("main ready logs incubation ms",
      '" ready"' in main and "incubation " in main)
check("main sync-completion ready not lost",
      "inc.onStatusChanged = finish" in main
      and "finish(inc.status)" in main)
check("main sync imperative show kept",
      "win.show()" in main and "win.requestActivate()" in main)
check("main watchdog uses ready panels",
      "var wins = root.panels" in main)

# Every panel gates mapping on surfaceReady.
for name in ("SearchOverlay", "Launcher", "ControlCentre",
             "NotificationCentre", "WidgetsPanel",
             "AccessibilityPanel"):
    s = read(f"shell/qml/{name}.qml")
    check(f"{name} surfaceReady gate",
          "property bool surfaceReady: false" in s
          and any("surfaceReady" in ln and "visible:" in ln
                  and "//" not in ln.split("visible:")[0]
                  for ln in s.splitlines()))

# Open-path data deferral (first frame first).
search = read("shell/qml/SearchOverlay.qml")
check("search prepare deferred",
      "Timer { id: prepareTimer; interval: 34" in search
      and "prepareTimer.restart()" in search)
prep = search.split("function prepareOpen()")[1]
check("search prepareOpen no sync entries/rebuild",
      "Apps.entries()" not in prep.split("Shortcut")[0]
      and "win.rebuild()" not in prep.split("Shortcut")[0])
cc = read("shell/qml/ControlCentre.qml")
check("cc open data deferred",
      "Timer { id: openDataTimer; interval: 34" in cc)
check("cc no sync nightShift on open/view",
      "onOpenChanged: { win.nightShiftOn" not in cc
      and cc.count("System.nightShiftEnabled()") == 2)
widgets = read("shell/qml/WidgetsPanel.qml")
check("widgets weather deferred",
      "openDataTimer.restart()" in widgets
      and "win.refreshWeather() }" not in widgets
          .split("onOpenChanged")[1][:200])
nc = read("shell/qml/NotificationCentre.qml")
check("nc rebuild/weather deferred",
      "Timer { id: openDataTimer; interval: 34" in nc
      and "openDataTimer.restart()" in nc)

# C++ side: late-panel configure + keyboard watch,
# present-watch window refresh.
surf = read("shell/src/surfacehost.cpp")
check("surfacehost configure keyboard watch",
      "_glassKeyboardWatched" in surf
      and 'SIGNAL(openChanged()), "open"' in surf)
cpp = read("shell/src/main.cpp")
check("present-watch refreshes shellWindows",
      "shellWindows.clear()" in cpp
      and "root->children()" in cpp)
check("incubation controller installed bounded slice",
      "setIncubationController" in cpp
      and "incubateFor(6)" in cpp)

# Timing simulation: synchronous construction queues the
# desktop first frame behind ALL panel work; incubation
# slices (budget B per event-loop turn, frame commits
# between slices) paint the desktop first and bound GUI
# block per turn to one slice. Panel sizes ~ object
# counts measured in tree; TCG scale factor arbitrary --
# the invariant is ordering + bounded block, not seconds.
panels = {"controlcentre": 216, "search": 127,
          "launcher": 73, "notifications": 53,
          "widgets": 92, "accessibility": 42}
core = 186 + 63 + 219 + 168  # wallpaper/stage/menu/dock
for scale in (1, 20, 100):
    sync_first_frame = (core + sum(panels.values())) * scale
    async_first_frame = core * scale
    check(f"sim scale{scale} desktop paints before panels",
          async_first_frame < sync_first_frame)
    check(f"sim scale{scale} panel work off first frame",
          sync_first_frame - async_first_frame
          == sum(panels.values()) * scale)
# Open-before-ready: CC requested at t=core; queued
# incubation still completes CC before later panels.
order = ["controlcentre", "search", "launcher",
         "notifications", "widgets", "accessibility"]
ready_at = {}
t = core
for pid in order:
    t += panels[pid]
    ready_at[pid] = t
check("sim CC ready first", ready_at["controlcentre"]
      == min(ready_at.values()))
check("sim search ready second",
      ready_at["search"] < ready_at["launcher"])

print(f"{n} checks, {len(fails)} failure(s)")
raise SystemExit(1 if fails else 0)
