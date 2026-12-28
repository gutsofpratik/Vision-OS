pragma Singleton
import QtQuick
// Self-import: without it Theme resolves to GlassUI's Theme in
// the linter (no mouseSwipePages there); ours is GlassShell's.
import GlassShell
// Panel state, rebuilt Dec 22 2026 (Pratik: "pura hata ke
// phirse banao"). One open panel at a time, named by id.
// Panels are persistent surfaces in Main.qml (Dec 23:
// Loader-created panels never mapped in VM); this
// singleton only owns WHICH panel is open.
//
// Outside-click race, handled once here instead of in six
// per-panel dismissTimers: clicking the menu-bar icon of an
// open panel first deactivates the panel (Main.qml reports
// closePanel(id, "outside")), then the icon's click handler
// calls togglePanel(id). Without a guard that reopens what
// the click meant to close. togglePanel therefore consumes
// a toggle that lands within 350 ms of an outside close of
// the same panel. Every other close (Esc, click-away inside
// the surface, picking an item) leaves toggling untouched.
//
// batch737 (Testing batch734 F1-F10): ids validated, lock/
// closeOverlays cancel drags + transient handoffs, outside
// guard invalidated on any real open/non-outside close,
// swipe clamps (no wrap) skipping disabled panels RTL-aware,
// state readonly behind entry points, closeTopmost is the
// shared Esc contract (innermost panel steps stay per-panel;
// Tab/arrows/type-ahead stay per-panel, Esc routes here).
QtObject {
    // Known ids (F3): an unknown panel/owner/CC view used to
    // map no surface / blank CC with only closeOverlays as
    // recovery. Refuse + return false, like requestSystemDialog.
    readonly property var panelIds: ["search", "launcher",
        "controlcentre", "notifications", "widgets",
        "accessibility"]
    readonly property var ownerIds: ["menu", "panel",
        "desktop", "dock"]
    readonly property var ccViewIds: ["", "main", "wifi",
        "bluetooth", "focus", "display", "sound", "edit", "add"]
    function isKnownPanel(id) { return panelIds.indexOf(id) >= 0 }
    function isKnownOwner(id) { return ownerIds.indexOf(id) >= 0 }
    function isKnownCcView(id) { return ccViewIds.indexOf(id) >= 0 }
    // Widgets pref mirrored by WidgetsPanel (F4): swipe must
    // not page into a panel the user disabled.
    property bool widgetsEnabled: true

    // Single overlay owner (Dec 23 crash family). Exactly one
    // owner at a time: opening any overlay claims ownership
    // here FIRST, synchronously closing the previous owner
    // before the new surface maps. Owners: "menu" | "panel" |
    // "desktop" | "dock". Readonly (F8): claim/release only.
    property string _overlayOwner: ""
    readonly property string overlayOwner: _overlayOwner
    signal closeOverlayRequested(string owner)
    function claimOverlay(owner) {
        if (!isKnownOwner(owner)) return false
        if (_overlayOwner === owner) return true
        var prev = _overlayOwner
        _overlayOwner = owner
        // Panel state lives here, so ShellState closes it
        // itself; the other three owners close on the signal.
        if (prev === "panel") _openPanel = ""
        else if (prev !== "") closeOverlayRequested(prev)
        // F9 reentrancy: a prev close handler that itself
        // claimed/toggled leaves owner != requested; abort so
        // the caller does not map believing it owns (two live
        // overlays, the Dec 23 crash family).
        if (_overlayOwner !== owner) return false // owner changed under us
        return true
    }
    function releaseOverlay(owner) {
        if (_overlayOwner === owner) _overlayOwner = ""
    }
    // batch887 F1: shared lock login state, mirrored on
    // every output's LockScreen (one state, mac grammar).
    property string lockError: ""
    property int lockAttempts: 0
    property bool lockMoreOpen: false
    property bool lockA11yOpen: false
    property string lockConfirmAction: ""
    property string _openPanel: ""
    readonly property string openPanel: _openPanel
    // Gen744 Spotlight-open black: present-watch polls
    // overlay state every 2 s, so a panel that opens and
    // self-closes between ticks (activation race before
    // first frame) left no transition for its close-damage
    // path and recovery fell to the 90/120 s slow stages.
    // Latch every panel edge here; main.cpp compares the
    // value for change only (wall clock, never mixed with
    // its monotonic frame clock).
    property double openPanelEdgeMs: 0
    // F5: partial swipe travel never leaks across panels.
    on_OpenPanelChanged: { swipeAccum = 0; swipeCooldownUntil = 0
                           openPanelEdgeMs = Date.now() }
    // Compatibility views for MenuBar/Dock/QA bindings.
    readonly property bool searchOpen: openPanel === "search"
    readonly property bool launcherOpen: openPanel === "launcher"
    readonly property bool controlCentreOpen:
        openPanel === "controlcentre"
    readonly property bool notificationsOpen:
        openPanel === "notifications"
    readonly property bool widgetsOpen: openPanel === "widgets"
    readonly property bool accessibilityOpen:
        openPanel === "accessibility"
    property bool _locked: false
    readonly property bool locked: _locked
    // Lock is the central invariant: locking closes every
    // panel, cancels any dock drag + pending handoffs (F1:
    // Launcher unmaps on lock so onReleased never fires and
    // the ghost/gap resurrected after unlock), clears the
    // outside guard; opening while locked is refused.
    on_LockedChanged: if (_locked) {
        closeOverlays(); swipeAccum = 0
        _systemDialogAction = ""; _outsideClosedId = "" }
    // The only user/logind lock entry. Without PAM there is no
    // honest unlock, so locking is refused outright instead of
    // showing a click-to-unlock fallback anyone could use.
    function requestLock() {
        if (!System.authAvailable) return false
        closeOverlays(); _locked = true; return true
    }
    // F8 explicit non-user entries (were direct locked=
    // writes bypassing the authAvailable refusal): crash
    // recovery re-raises a lock that already existed (marker/
    // logind), QA surface still checks auth, forceUnlock is
    // the authenticated/invisible-lock recovery path only.
    function recoverLock() { closeOverlays(); _locked = true }
    function qaLock() { return requestLock() }
    function forceUnlock() { _locked = false }
    // Look-up word handed from another panel (Launcher) to Search.
    property string pendingSearchText: ""
    // Menu-bar Wi-Fi icon opens Control Centre straight on
    // its Wi-Fi detail (mac grammar): pendingCcView, CC
    // consumes it on open (or immediately if already open).
    property string pendingCcView: ""
    function openControlCentre(view) {
        if (_locked || !isKnownCcView(view || "")) return false
        if (openPanel === "controlcentre") {
            pendingCcView = view || ""; return true }
        // F2: set the pending only once the open is accepted;
        // a consumed toggle must not leave a stale view for
        // the next unrelated CC open.
        if (!togglePanel("controlcentre")) return false
        pendingCcView = view || ""
        return true
    }
    // F2 same shape for Launcher look-up / emoji handoff.
    function openSearchWithText(word) {
        if (_locked || openPanel === "search") return false
        pendingSearchText = word || ""
        if (!togglePanel("search")) {
            pendingSearchText = ""; return false }
        return true
    }
    function isOpen(id) { return openPanel === id }
    function showPanel(id) {
        if (_locked || !isKnownPanel(id)) return false
        if (!claimOverlay("panel")) return false
        _openPanel = id
        _outsideClosedId = "" // F2: real open invalidates guard
        return true
    }
    property string _outsideClosedId: ""
    property double _outsideClosedMs: 0
    function togglePanel(id) {
        if (!isKnownPanel(id)) return false
        if (openPanel === id) {
            _openPanel = ""; releaseOverlay("panel")
            _outsideClosedId = "" // F2 non-outside close
            return true }
        if (_locked) return false
        if (id === _outsideClosedId
                && Date.now() - _outsideClosedMs < 350) {
            _outsideClosedId = ""
            return false
        }
        // Claim before mapping: closes menu/desktop/Dock
        // context synchronously, never two overlays live.
        if (!claimOverlay("panel")) return false
        _openPanel = id
        _outsideClosedId = ""
        return true
    }
    function closePanel(id, reason) {
        if (openPanel !== id) return
        if (reason === "outside") {
            _outsideClosedId = id
            _outsideClosedMs = Date.now()
        } else _outsideClosedId = "" // F2
        _openPanel = ""
        releaseOverlay("panel")
    }
    // Launcher -> Dock drag-to-pin: Launcher owns the grab,
    // publishes dragged app + GLOBAL pointer here; Dock.qml
    // renders gap/ghost and owns the drop (pin + order).
    property bool dockDragActive: false
    property bool dockDropAccepted: false
    property string dockDragExec: ""
    property string dockDragName: ""
    property string dockDragIcon: ""
    property real dockDragGlobalX: -9999
    property real dockDragGlobalY: -9999
    signal dockDropRequested(string exec, real globalX,
                             real globalY)
    function beginDockDrag(exec, name, icon, gx, gy) {
        // F6: never overwrite a live drag, never while locked,
        // never empty/non-finite (NaN poisoned Dock gap math,
        // blank ghost). First drag keeps its drop.
        if (dockDragActive || locked) return false
        if (!exec || !name || !isFinite(gx) || !isFinite(gy))
            return false
        dockDragExec = exec; dockDragName = name
        dockDragIcon = icon || ""
        dockDragGlobalX = gx; dockDragGlobalY = gy
        dockDragActive = true
        return true
    }
    function moveDockDrag(gx, gy) {
        if (!dockDragActive || !isFinite(gx) || !isFinite(gy))
            return
        dockDragGlobalX = gx; dockDragGlobalY = gy
    }
    function endDockDrag(drop, gx, gy) {
        if (!dockDragActive) return
        var exec = dockDragExec
        dockDropAccepted = false
        dockDragActive = false
        dockDragExec = ""; dockDragName = ""
        dockDragIcon = ""
        dockDragGlobalX = -9999; dockDragGlobalY = -9999
        if (drop && exec !== "" && isFinite(gx) && isFinite(gy))
            dockDropRequested(exec, gx, gy)
    }
    function toggleSearch() { return togglePanel("search") }
    function toggleLauncher() { return togglePanel("launcher") }
    function toggleControlCentre() {
        return togglePanel("controlcentre") }
    function toggleNotifications() {
        return togglePanel("notifications") }
    function toggleWidgets() { return togglePanel("widgets") }
    function toggleAccessibility() {
        return togglePanel("accessibility") }
    // Dismiss EVERY overlay family (desktop click-away, lock,
    // menu "close panels"). F1/F9: also cancels dock drag +
    // pending handoffs + outside guard, notifies all four
    // families incl. "panel"; system dialog is NOT touched
    // here (requestSystemDialog/closeSystemDialog own it,
    // lock clears it in on_LockedChanged). Owner cleared
    // first so owners' releaseOverlay calls are no-ops;
    // every close is idempotent, cannot recurse. Dock
    // window-preview is not an owner (hover must not close
    // menus) but is notified via "dock" (Dec 25 audit).
    function closeOverlays() {
        endDockDrag(false, -9999, -9999)
        pendingSearchText = ""; pendingCcView = ""
        _outsideClosedId = ""
        _overlayOwner = ""
        if (_openPanel !== "") _openPanel = ""
        closeOverlayRequested("panel")
        closeOverlayRequested("menu")
        closeOverlayRequested("desktop")
        closeOverlayRequested("dock")
    }
    // F10 shared Esc contract: dismiss only the topmost
    // surface (system dialog first, then the overlay owner);
    // next Esc dismisses the next. Panels keep innermost
    // steps (edit mode, filter, sub-view) before calling this.
    function closeTopmost(reason) {
        if (_systemDialogAction !== "") {
            closeSystemDialog(); return true }
        if (_overlayOwner === "panel" && _openPanel !== "") {
            closePanel(_openPanel, reason); return true }
        if (_overlayOwner !== "") {
            var owner = _overlayOwner
            _overlayOwner = ""
            closeOverlayRequested(owner)
            return true }
        if (_openPanel !== "") {
            closePanel(_openPanel, reason); return true }
        return false
    }
    // System dialog (Restart/Shut Down/Log Out): "" = closed.
    // Never while locked. Opening closes every panel.
    property string _systemDialogAction: ""
    readonly property string systemDialogAction:
        _systemDialogAction
    function requestSystemDialog(action) {
        if (_locked) return false
        if (_systemDialogAction !== "") return false
        if (action !== "restart" && action !== "shutdown"
                && action !== "logout") return false
        closeOverlays()
        _systemDialogAction = action
        return true
    }
    function closeSystemDialog() { _systemDialogAction = "" }
    // Settings > Mouse > Swipe between pages: horizontal
    // scrolling inside an open panel pages to the neighbour.
    // F4: clamps at ends (macOS stops, never tours menu-bar
    // extras / wraps Accessibility->Spotlight), skips disabled
    // widgets, direction mirrored under RTL; swap is instant
    // so Reduce Motion needs no slide (consumers honour RM).
    // F5: validate panel before accumulating/arming cooldown.
    property real swipeAccum: 0
    property double swipeCooldownUntil: 0
    property double swipeLastAt: 0
    function noteHorizontalScroll(deltaX) {
        if (!Theme.mouseSwipePages || _locked) return
        if (!isKnownPanel(openPanel)) return
        var now = Date.now()
        if (now < swipeCooldownUntil) return
        if (now - swipeLastAt > 800) swipeAccum = 0
        swipeLastAt = now
        swipeAccum += deltaX
        if (Math.abs(swipeAccum) < 120) return
        var dir = swipeAccum > 0 ? 1 : -1
        if (Qt.application.layoutDirection === Qt.RightToLeft)
            dir = -dir
        swipeAccum = 0
        var order = panelIds.filter(function(id) {
            return id !== "widgets" || widgetsEnabled })
        var at = order.indexOf(openPanel)
        if (at < 0) return
        var next = at + dir
        if (next < 0 || next >= order.length) return // clamp
        _openPanel = order[next]
        // Arm AFTER the change: on_OpenPanelChanged resets it.
        swipeCooldownUntil = now + 600
    }
}
