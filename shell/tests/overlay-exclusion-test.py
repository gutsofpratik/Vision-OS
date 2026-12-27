#!/usr/bin/env python3
"""Overlay mutual-exclusion guards (Dec 23 2026 crash family).

Pratik reports: (a) top-bar menu hover, no select, desktop
right-click -> shell crash; (b) right-click dialog -> click
outside crash; (c) Dock icon right-click dialog -> click
anywhere crash. Root architecture: three independent overlay
owners (MenuBar.openMenu, ShellState.openPanel, Wallpaper
deskCtxOpen) plus Dock contextName, zero mutual exclusion;
desktop right-click closed nothing; menu click-away was
LeftButton-only; FocusedApp churn rebuilt menu delegates
mid-hover; stale pending submenu timers survived switches.

Fix contract pinned here: single overlay owner in ShellState
(claim before mapping, previous owner closes synchronously),
both-button click-away everywhere, menu rows snapshot while
open, titles refresh queued while open, submenu open deferred
+ pending state owner-checked and cleared, panel show/hide
reentry guard in Main.qml.
"""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

state = read("shell/qml/ShellState.qml")
menu = read("shell/qml/MenuBar.qml")
wall = read("shell/qml/Wallpaper.qml")
dock = read("shell/qml/Dock.qml")
main = read("shell/qml/Main.qml")

# --- ShellState: single owner registry ---
check("state overlayOwner", 'readonly property string overlayOwner' in state)
check("state close signal",
      "signal closeOverlayRequested(string owner)" in state)
check("state claim fn", "function claimOverlay(owner)" in state)
check("state release fn", "function releaseOverlay(owner)" in state)
check("state claim sets owner before closing prev",
      state.index("overlayOwner = owner")
      < state.index("closeOverlayRequested(prev)"))
check("state claim closes panel itself",
      'if (prev === "panel") _openPanel = ""' in state)
check("state release only by owner",
      "if (_overlayOwner === owner) _overlayOwner" in state)
check("state togglePanel claims before open",
      state.index('claimOverlay("panel")')
      < state.index("openPanel = id", state.index("function togglePanel")))
check("state showPanel claims", state.count('claimOverlay("panel")') >= 2)
check("state toggle-close releases",
      'openPanel = ""; releaseOverlay("panel")' in state)
check("state closePanel releases",
      state.count('releaseOverlay("panel")') >= 2)
# Dec 25: notify EVERY family, not only the recorded owner --
# the Dock preview is not an owner and survived click-away.
check("state closeOverlays dismisses all families",
      'closeOverlayRequested("menu")' in state
      and 'closeOverlayRequested("desktop")' in state
      and 'closeOverlayRequested("dock")' in state)
check("state lock closes overlays",
      "on_LockedChanged: if (_locked) {" in state and "closeOverlays()" in state)
check("state outside race guard kept", "< 350" in state)

# --- MenuBar: claim/release + close on request ---
check("menu claims on open", 'ShellState.claimOverlay("menu")' in menu)
check("menu releases on close", 'ShellState.releaseOverlay("menu")' in menu)
check("menu closes on request",
      'function onCloseOverlayRequested(owner)' in menu
      and 'if (owner === "menu") win.closeAll()' in menu)
check("menu claim inside onOpenMenuChanged",
      menu.index("onOpenMenuChanged")
      < menu.index('claimOverlay("menu")')
      < menu.index("onSubmenuChanged"))
# Click-away both buttons (right-click dead zone was report a).
i = menu.index("Click-away covers the whole")
check("menu click-away both buttons",
      "acceptedButtons: Qt.LeftButton | Qt.RightButton"
      in menu[i:i + 900])
# Snapshot rows: no binding rebuild on FocusedApp churn.
check("menu shownItems is snapshot property",
      "property var shownItems: []" in menu)
check("menu rebuildShownItems fn",
      "function rebuildShownItems()" in menu)
check("menu no readonly shownItems binding",
      "readonly property var shownItems" not in menu)
check("menu rebuild on open/switch only",
      "if (win.openMenu !== \"\")\n                             win.rebuildShownItems()"
      in menu)
check("menu rebuild on confirm arm",
      "onConfirmActionChanged" in menu)
check("menu rebuild on appearance flip",
      "function onLightChanged()" in menu)
check("menu rebuild on display refill",
      menu.count("win.rebuildShownItems()") >= 4)
# Titles queued while open + stale validation.
check("menu titles queue flag",
      "property bool _titlesRefreshPending" in menu)
check("menu refreshTitles queues while open",
      "if (win.openMenu !== \"\") {\n            win._titlesRefreshPending = true"
      in menu)
check("menu queued titles applied on close",
      "win._titlesRefreshPending = false" in menu)
check("menu stale openMenu validation",
      'win.openMenu.indexOf("menu:") === 0' in menu
      and "Qt.callLater" in menu)
# Pending submenu hygiene (candidate 5) + deferred open (cand. 2).
check("menu pending owner tracked",
      "property string pendingSubmenuOwner" in menu)
check("menu pending fire owner-checked",
      "win.pendingSubmenuOwner === win.openMenu" in menu)
check("menu submenu open deferred not synchronous",
      "submenuOpenTimer.triggered()" not in menu
      and "Qt.callLater(function() { win._firePendingSubmenu() })" in menu)
check("menu closeAll clears pending",
      menu.count("win.pendingSubmenuItem = null") >= 3
      and menu.count('win.pendingSubmenuOwner = ""') >= 3)
check("menu switch stops both submenu timers",
      menu.count("submenuOpenTimer.stop()") >= 3
      and menu.count("submenuCloseTimer.stop()") >= 3)
check("menu hoverNoSubmenu clears pending owner",
      "win.pendingSubmenuIndex = -1; win.pendingSubmenuOwner" in menu)

# --- Wallpaper: claim first, both buttons dismiss ---
check("wall sync overlay fn", "function _syncDesktopOverlay()" in wall)
check("wall claims desktop", 'claimOverlay("desktop")' in wall)
check("wall releases desktop", 'releaseOverlay("desktop")' in wall)
check("wall closes on request",
      'if (owner === "desktop")' in wall
      and "win.closeDesktopMenus()" in wall)
i = wall.index("onClicked: mouse => {", wall.index("MouseArea { anchors.fill: parent\n        acceptedButtons"))
check("wall right-click claims before opening desk menu",
      wall.index('ShellState.claimOverlay("desktop")', i)
      < wall.index("win.deskCtxOpen = true", i))
check("wall left-click dismisses every overlay",
      "var hadOverlay = ShellState.overlayOwner" in wall
      and "ShellState.closeOverlays()" in wall)
check("wall item right-click claims",
      wall.count('ShellState.claimOverlay("desktop")') >= 2)
check("wall item left-click dismisses other overlay",
      'ShellState.overlayOwner\n                                       !== "desktop"'
      in wall)
i = wall.index("visible: win.deskMenuPath")
check("wall item-menu click-away both buttons",
      "acceptedButtons: Qt.LeftButton | Qt.RightButton"
      in wall[i:i + 700])
i = wall.index("visible: win.deskCtxOpen")
check("wall desk-menu click-away both buttons",
      "acceptedButtons: Qt.LeftButton | Qt.RightButton"
      in wall[i:i + 300])

# --- Dock: claim context/stack, clean outside dismiss ---
check("dock context claims", dock.count('claimOverlay("dock")') >= 2)
check("dock releases", dock.count('releaseOverlay("dock")') >= 2)
check("dock closes on request",
      'if (owner === "dock")' in dock)
i = dock.index("function openContext")
check("dock claim before contextName maps",
      dock.index('claimOverlay("dock")', i)
      < dock.index("win.contextName = name", i))
i = dock.index("Click-away inside the surface")
check("dock click-away both buttons",
      "acceptedButtons: Qt.LeftButton | Qt.RightButton"
      in dock[i:i + 700])
check("dock empty stack releases claim",
      dock.count('ShellState.releaseOverlay("dock")') >= 3)
check("dock activation grace kept (never-activated guard)",
      "_ctxWasActive" in dock and "> 600" in dock)

# --- Main: panel sync reentry guard (candidate 4) ---
check("main sync guard flag", "property bool _panelSyncing" in main)
check("main sync pending flag", "property bool _panelSyncPending" in main)
check("main nested sync only marks pending",
      "root._panelSyncPending = true; return" in main)
check("main pending reruns deferred",
      "Qt.callLater(function() { root.syncPanels() })" in main)
check("main openPanel drives guarded sync",
      "function onOpenPanelChanged() { root.syncPanels() }" in main)
check("main imperative show/hide kept",
      "win.show()" in main and "win.hide()" in main)

# --- Window-move additions (same crash round) ---
session = read("profile/airootfs/usr/local/bin/glass-session")
check("session blur stand-down fn", "glass_vm_effects_off()" in session)
check("session blur off on VM", "blurEnabled=false" in session)
check("session software-env stand-down",
      "LIBGL_ALWAYS_SOFTWARE" in session
      and "QT_QUICK_BACKEND" in session)
check("session real GPU untouched gate",
      "vmwgfx|bochs-drm|virtio-pci" in session)
check("menu focus churn coalesced",
      "function noteFocusChurn()" in menu
      and "titlesChurnTimer" in menu)
check("menu churn leading edge instant", ">= 300" in menu)
gw = read("apps/glass-ui/qml/GlassWindow.qml")
check("glasswindow dblclick deferred",
      "Qt.callLater(function() {\n                                 win.toggleMaximised() })"
      in gw)
check("glasswindow resize loader survives snap",
      "active: win.resizable" in gw
      and "active: win.chromeActive && win.resizable" not in gw)
check("glasswindow resize hidden when maximised",
      "visible: win.chromeActive" in gw)

# --- Dock dismiss deferral (context-dismiss audit) ---
check("dock keyboardHold", 'property string keyboardHold' in dock)
check("dock close defers shown collapse",
      "contextDismissTimer.restart()" in dock
      and "stackDismissTimer.restart()" in dock)
check("dock dismiss timer clears keyboard",
      'win.keyboardHold = ""' in dock)
check("dock open sets keyboardHold", "win.keyboardHold = name" in dock)
check("dock click-away visible through fade",
      "visible: win.contextShown || win.stackShown" in dock)
check("dock click-away enabled logical only",
      'enabled: win.contextName !== "" || win.stackOpen' in dock)
check("dock input mask grown only",
      "function updateInputMask()" in dock
      and "SurfaceHost.setInputRects(win, [])" in dock)
maincpp = read("shell/src/main.cpp")
check("main watches keyboardHold",
      "keyboardHoldChanged" in maincpp)
check("present-watch overlay truth direct (Dec 27)",
      "presentWatchShellState" in maincpp
      and "engine.singletonInstance" not in maincpp)
check("present-watch lock exempt kept",
      "GlassLock::markerPath()" in maincpp)
surf = read("shell/src/surfacehost.cpp")
check("surfacehost setInputRects", "setInputRects" in surf)

print(f"{n - len(fails)}/{n} checks passed")
sys.exit(1 if fails else 0)
