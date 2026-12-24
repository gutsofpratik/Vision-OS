#!/usr/bin/env python3
"""Dock drag + Spotlight-open regression guards (gen727.1 QEMU).

727.1 real QMP drags: Calculator 636->510 and Photos reorder
FAIL, drag-out unpin FAIL, tooltip/magnify alive. Spotlight:
search clicks x3 + Meta, no pill/card; CC + Launcher opened
in the same session; gen726.1 Spotlight PASS.

Roots pinned here:
- QMP drag holds 1.2 s before moving; force-click
  press-and-hold opens the context menu at ~625 ms, before
  the first move. Drag start must close that menu instead
  of fighting its grown surface/mask/keyboard flip.
- dockThickness grew at ANY drag start: a layer-surface
  resize + input-mask churn inside the implicit grab.
  Reorder must not resize; only drag-out grows.
- Context dismiss collapse must not land mid-drag.
- Grab cancel past the drag-out threshold = release-out
  (unpin), not a silent snap-back.
- Panels had no present watchdog: logically open +
  visible with no frameSwapped stayed invisible forever
  (core surfaces got remap in main.cpp, panels did not).
  Main.qml remaps an open panel once after 8 s frameless.
Logic mirrors simulate the hold/thickness/watchdog state
machines; VM real-drag/Spotlight proof is QEMU/VMware, not
this file.
"""
import pathlib
import sys

ROOT = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else \
    pathlib.Path(__file__).resolve().parents[2]
fails = []
count = 0


def check(cond, name):
    global count
    count += 1
    print(("ok - " if cond else "FAIL - ") + name)
    if not cond:
        fails.append(name)


def read(rel):
    return (ROOT / rel).read_text(errors="replace")


dock = read("shell/qml/Dock.qml")
main = read("shell/qml/Main.qml")
menubar = read("shell/qml/MenuBar.qml")
search = read("shell/qml/SearchOverlay.qml")
state = read("shell/qml/ShellState.qml")

# --- hold-then-drag: menu opened by press-and-hold ---
check("pressAndHoldInterval: win.forceClick" in dock,
      "force-click press-and-hold still wired")
check("950 - 650" in dock and "win.clickPressure" in dock,
      "hold interval from click pressure (~625ms default)")
# QMP driver hold (1.2 s) exceeds the default interval:
check(1200 > round(950 - 650 * 0.5),
      "scripted 1.2s hold fires press-and-hold before moving")
drag_start = dock.split("if (!win.dragging\n"
                        "                                        "
                        "&& (Math.abs(delta) > 10")[1] \
    .split("win.dragging = true")[0]
check("win.closeContext()" in drag_start,
      "drag start closes hold-opened context menu")
check("win.forceClicked = false" in drag_start,
      "drag start clears force-click flag")
check("preventStealing: true" in dock,
      "cell drag grab cannot be stolen")

# --- no surface resize at reorder drag start ---
check("readonly property real dockThickness: win.dragging\n"
      "            && win.dragOut" in dock,
      "surface grows only on drag-out, not reorder start")
check("readonly property real dockThickness: win.dragging\n"
      "            ?" not in dock,
      "old any-drag thickness growth gone")
# Thickness state machine mirror (uiScale 800/720, icon 42):
def thickness(dragging, drag_out, context_shown):
    if dragging and drag_out:
        return max(124 + 42 * 2.6, 340 if context_shown else 0)
    if context_shown:
        return 340
    return 124
check(thickness(False, False, False)
      == thickness(True, False, False),
      "reorder drag start: thickness unchanged (no resize)")
check(thickness(True, True, False) > 124,
      "drag-out still grows surface for icon/poof")
check(thickness(True, False, True) == 340,
      "hold-opened menu thickness held through drag")

# --- dismiss collapse deferred while dragging ---
dismiss = dock.split("Timer { id: contextDismissTimer")[1] \
    .split("function contextAction")[0]
check("if (win.dragging) { restart(); return }" in dismiss,
      "context dismiss collapse deferred mid-drag")

# --- cancel past drag-out threshold unpins ---
cancel = dock.split("onCanceled: {")[1].split("onEntered:")[0]
check("win.dragOut" in cancel
      and "Apps.setDockPinned(" in cancel,
      "grab cancel past drag-out threshold unpins")
check("win.resetDrag()" in cancel,
      "cancel still resets drag state")
check("win.dragJustEnded = true" in cancel,
      "cancel release click cannot launch")

# --- Spotlight open path unchanged + watchdog ---
check("onClicked: ShellState.toggleSearch()" in menubar,
      "search icon click toggles search")
check('function toggleSearch() { togglePanel("search") }'
      in state, "toggleSearch routes to panel state")
check('objectName: "search"' in search
      and "visible: open || closing" in search,
      "search surface visible binding intact")
check("win.show()" in main and "win.requestActivate()" in main,
      "syncPanels shows + activates open panel")
check("panelWatchTimer" in main
      and "no first frame in 8s, remapping" in main,
      "panel first-frame watchdog remaps once")
check("root._panelRemapped[id] = true" in main
      and "root._panelRemapped[id] = false" in main,
      "remap once per open, cleared on close")
watch = main.split("Timer { id: panelWatchTimer")
check(len(watch) > 1
      and "ShellState.isOpen(id)" in watch[1].split(
          "Connections")[0],
      "watchdog only remaps logically open panels")
# Watchdog state machine mirror:
def watchdog(open_ms, now, remapped, is_open):
    return bool(open_ms and is_open and not remapped
                and now - open_ms > 8000)
check(watchdog(1000, 9001, False, True),
      "frameless open panel remaps after 8s")
check(not watchdog(1000, 9000, False, True),
      "slow TCG panel inside 8s untouched")
check(not watchdog(1000, 60000, True, True),
      "no remap loop")
check(not watchdog(1000, 60000, False, False),
      "closed panel never remapped")
check(not watchdog(0, 60000, False, True),
      "panel that swapped a frame never remapped")

print(f"{count - len(fails)}/{count} ok")
sys.exit(1 if fails else 0)
