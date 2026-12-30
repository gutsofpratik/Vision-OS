#!/usr/bin/env python3
"""Dock magnification-reset + pin/unpin + drag guards.

Pratik Dec 24 2026: "dock me app open krne ke baad bhi woh
upar magnification dikhta" + "i cannot unpin apps and drags
app in the dock".

Roots pinned here:
- Magnification stuck: cellMouse re-wrote pointerX from the
  magnified icon's extended hit area after plateHover had
  cleared it; no later event reset it.
- Drag dead: move handler gated on mouse.button (NoButton
  on positionChanged) and delta in scaled local coords.
- No drag-out unpin, no Launcher drag-to-pin source.
Logic simulations mirror the QML algorithms (commitDrag,
insertion index, scaleFor) so order/geometry regressions
fail here without a compositor. VM real-drag proof is the
coordinator's QEMU step; this file is the guard, not proof.
"""
import math
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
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
launcher = read("shell/qml/Launcher.qml")
state = read("shell/qml/ShellState.qml")
apps = read("shell/src/appsmodel.cpp")

# --- magnification reset: gated writes + clearHover funnel ---
check("function clearHover()" in dock, "clearHover funnel exists")
check("win.pointerX = -9999" in dock, "clearHover resets pointerX")
check("else if (plateHover.hovered)" in dock,
      "cell pointer write gated on plate hover")
check("if (!hovered || win.dragging) return" in dock,
      "plate point write gated on hovered")
check(dock.count("win.clearHover()") >= 10,
      f"clearHover wired on all loss paths ({dock.count('win.clearHover()')})")
check("onCanceled:" in dock, "cell cancel resets drag/hover")
check("if (!plateHover.hovered && !win.dragging" in dock,
      "window-map belt clears stale magnification")
check("win.resetDrag()\n                      win.clearHover()" in dock,
      "lock clears drag+hover")
check("else win.clearHover() }" in dock,
      "auto-hide slide-away clears hover")
check("if (!win.magnify) win.clearHover()" in dock,
      "magnification pref off clears stale pointer")
# P0 Dec 25: launch -> icon scaled up -> click outside
# crashed shell. Launch settles hover; focus-loss and
# overlay dismiss close preview too; preview close
# republishes rects/input mask (no stale expanded band).
check("win.closeContext()\n        // Launch settles" in dock
      and dock.count("win.clearHover()") >= 11,
      "launch click settles magnification immediately")
check("win.clearHover(); win.closePreview() }" in dock,
      "focus loss clears hover+preview even with context open")
check("win.closePreview()\n                          if (!plateHover.hovered)" in dock,
      "overlay dismiss closes preview before clearHover")
check("if (wasShown) win.trackRects()" in dock,
      "preview close republishes rects/input mask")
check("Behavior on y { enabled: !Theme.reduceMotion" in dock,
      "side-dock shift springs (was snap)")
check(dock.count("SpringAnimation {\n                                spring: Theme.springDock") >= 2,
      "scale+shift spring both ways")

# --- drag grammar roots ---
check("(mouse.pressedButtons" in dock
      and "& Qt.LeftButton) === 0" in dock,
      "move gate uses pressedButtons, not mouse.button")
check("mouse.button\n                                           !== Qt.LeftButton" not in dock.split("onPositionChanged")[1].split("onReleased")[0],
      "no mouse.button gate inside move handler")
check("pressPlateAlong" in dock and "mapToItem(plate," in dock,
      "drag delta in plate coordinates")
check("function isDraggableCell" in dock
      and 'win.execBin(e.exec) !== "glass-files"' in dock,
      "Files/Apps fixed, everything else draggable")
check("win.dragOut = outDist" in dock
      and "win.iconSize * 1.1" in dock,
      "drag-out threshold past plate")
check("Apps.setDockPinned(\n                                                    entry.exec,\n                                                    false)" in dock,
      "drag-out release unpins")
check("win.startPoof(" in dock and "poofAnim" in dock,
      "poof on drag-out unpin")
check("if (win.dragOut)\n            return idx > win.dragIndex ? -win.pitch : 0" in dock,
      "neighbours close gap while dragged out")
check("dragJustEndedTimer" in dock,
      "stale drag-click flag expires")
check("if (!win.forceClick || win.dragging" in dock,
      "press-and-hold menu cannot fire mid-drag")
check("win.dwellCancel(\n                                    \"app:\" + (cell.modelData.exec || cell.modelData.name))" in dock,
      "press cancels dwell launch")
check("function commitDrag(di, dt)" in dock, "commitDrag by index")
check("Apps.setDockPinned(dragged.exec, true)" in dock,
      "recent dragged into pinned group keeps in Dock")
check("Math.max(1,\n                                        Math.min(tMax, t))" in dock,
      "drag target clamped out of Files slot")

# --- unpin menu + persistence (backend) ---
check('"Remove from Dock"' in dock, "Remove row offered")
check('Apps.setDockPinned(exec, action === "keep")' in dock,
      "menu Keep/Remove reaches backend")
check("dock/removedExecs" in apps and "removedIdx" in apps,
      "removed list persisted + honoured in dock()")
check("removedIdx suppresses pinning, never the" in apps,
      "running removed app stays running-only")
check(apps.count("s.sync();") >= 2, "pin/order writes sync to disk")
check("dock/orderExecs" in apps and "m_settings->setValue(\n            QStringLiteral(\"dock/orderExecs\"), clean)" in apps,
      "order write mirrored vs deferred-sync resurrection")
check("if(s.status()!=QSettings::NoError) return false;" in apps,
      "failed sync reports honestly")

# --- Launcher drag-to-pin channel ---
check("dockDragActive" in state and "dockDropRequested" in state,
      "ShellState drag channel")
check("function beginDockDrag" in state
      and "function endDockDrag" in state, "drag begin/end")
check("preventStealing: true" in launcher,
      "grid Flickable cannot steal app drag")
check("ShellState.beginDockDrag(" in launcher
      and "ShellState.moveDockDrag(" in launcher
      and "ShellState.endDockDrag(true," in launcher,
      "launcher publishes drag lifecycle")
check("dockDropAccepted" in launcher
      and "ShellState.closeOverlays()" in launcher,
      "accepted drop closes launcher, else snap back")
check("dragGhost" in launcher and "extGhost" in dock,
      "ghost in launcher + insertion ghost in dock")
check("function dropExternal(exec, gx, gy)" in dock,
      "dock owns drop decision")
check("Apps.setDockPinned(exec, true)" in dock
      and "Apps.setDockOrder(list)" in dock,
      "drop pins at slot + persists order")
check("function extShift(idx)" in dock
      and "win.pitch / 2" in dock, "insertion gap parts neighbours")
check("gx < 24" in dock and "Screen.height - 24" in dock,
      "external drag reveals auto-hidden dock at edge")
check("if (win.dragging) { restart(); return }" in dock,
      "auto-hide never slides plate away mid-drag")

check("win.dragging\n            && win.dragOut\n"
      "            ? Math.max(112 * win.uiScale" in dock,
      "surface grows on drag-out only (reorder resize "
      "mid-grab killed gen727.1 drags)")
check("&& !win.vertical" in dock and "&& win.vertical" in dock,
      "shift spring axis-gated (bounce axis unsprung)")
check("Math.max(cross, -44 * win.uiScale)" in dock,
      "poof clamped on-surface")

# --- logic simulation: commitDrag order ---
ENT = [("Files", 0), ("Apps", 0), ("A", 0), ("B", 0),
       ("C", 0), ("D", 0), ("R", 1)]


def is_pinned(e):
    return e[0] != "Apps" and e[1] == 0


def commit(di, dt):
    dragged = ENT[di]
    if dragged[1] == 1:  # recent -> pin at slot
        last = max(i for i, e in enumerate(ENT) if is_pinned(e))
        if dt < 1 or dt > last + 1:
            return None
        pos = sum(1 for k in range(dt) if is_pinned(ENT[k]))
        kept = [e[0] for e in ENT if is_pinned(e)]
        kept.insert(min(pos, len(kept)), dragged[0])
        return kept
    if dt == di:
        return [e[0] for e in ENT if is_pinned(e)]
    lst, pos = [], 0
    for i, e in enumerate(ENT):
        if not is_pinned(e) or i == di:
            continue
        lst.append(e[0])
        if (i <= dt if dt > di else i < dt):
            pos += 1
    lst.insert(pos, dragged[0])
    return lst


check(commit(2, 5) == ["Files", "B", "C", "D", "A"],
      "sim: drag A to end")
check(commit(5, 2) == ["Files", "D", "A", "B", "C"],
      "sim: drag D to first movable slot")
check(commit(3, 4) == ["Files", "A", "C", "B", "D"],
      "sim: drag B one right swaps")
check(commit(4, 3) == ["Files", "A", "C", "B", "D"],
      "sim: drag C one left swaps")
check(commit(2, 2) == ["Files", "A", "B", "C", "D"],
      "sim: drop on self is identity")
check(commit(6, 3) == ["Files", "A", "R", "B", "C", "D"],
      "sim: recent pinned at slot")
check(commit(6, 6) == ["Files", "A", "B", "C", "D", "R"],
      "sim: recent pinned at end of pinned group")
check(commit(6, 7) is None, "sim: recent dropped in recents no-op")
check(all(commit(di, dt)[0] == "Files"
          for di in range(2, 6) for dt in range(1, 6)),
      "sim: Files never leaves first slot")

# --- logic simulation: external insertion index ---
PITCH, ORIGIN, LAST = 45.0, 100.0, 5


def insert_index(along):
    return max(1, min(LAST + 1,
                      math.floor((along - ORIGIN) / PITCH + 0.5)))


check(insert_index(ORIGIN) == 1, "sim: drop on Files clamps to slot 1")
check(insert_index(ORIGIN + 2 * PITCH) == 2,
      "sim: drop on A inserts before A")
check(insert_index(ORIGIN + 2.6 * PITCH) == 3,
      "sim: drop past A centre inserts after A")
check(insert_index(ORIGIN + 99 * PITCH) == LAST + 1,
      "sim: drop far right clamps to pinned end")
check(insert_index(-500) == 1, "sim: drop far left clamps to slot 1")

# --- logic simulation: magnification scale/reset ---
AMP, SIGMA = 0.5, PITCH * (0.85 + 0.35 * 0.5)


def scale_for(centre, pointer):
    d = centre - pointer
    if d > PITCH * 4 or d < -PITCH * 4:
        return 1.0
    q = d / SIGMA
    return 1 + AMP * math.exp(-q * q)


check(abs(scale_for(200, 200) - 1.5) < 1e-9,
      "sim: peak magnification 1.5x at pointer")
check(scale_for(200, -9999) == 1.0,
      "sim: cleared pointer resets scale to 1")
check(1.0 < scale_for(245, 200) < 1.5,
      "sim: neighbour falloff between 1 and peak")
check(scale_for(290, 200) < scale_for(245, 200),
      "sim: falloff monotonic with distance")
check(scale_for(200 + PITCH * 5, 200) == 1.0,
      "sim: far icons unmagnified")

# --- logic simulation: gated vs ungated hover writes ---
def hover_sequence(gated):
    """hover icon, click, move up through magnified band, leave."""
    pointer, plate_hovered = -9999, False
    plate_hovered = True
    pointer = 200            # move over plate icon
    # click launches app; pointer moves up: leaves plate,
    # crosses magnified icon's extended hit area, then app.
    plate_hovered = False
    pointer = -9999          # plateHover clearHover
    if not gated or plate_hovered:
        pointer = 200        # cell move in extended band
    # pointer now in app window: no more Dock events.
    return pointer


check(hover_sequence(gated=False) == 200,
      "sim: old ungated write reproduces stuck magnification")
check(hover_sequence(gated=True) == -9999,
      "sim: gated write resets after launch+leave")

# --- brace balance (sandbox has no qmllint) ---
for rel in ("shell/qml/Dock.qml", "shell/qml/Launcher.qml",
            "shell/qml/ShellState.qml"):
    txt = read(rel)
    check(txt.count("{") == txt.count("}"),
          f"brace balance {rel} ({txt.count('{')}/{txt.count('}')})")

print(f"{'FAIL' if fails else 'PASS'}: {count} checks, "
      f"{len(fails)} failures")
sys.exit(1 if fails else 0)
