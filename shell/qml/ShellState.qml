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
QtObject {
    // Single overlay owner (Dec 23 crash family, Pratik:
    // top-bar menu hover -> desktop right-click crashed the
    // shell; Dock/desktop context -> click anywhere crashed
    // it). Four overlay families used to track themselves
    // independently -- MenuBar.openMenu, openPanel below,
    // Wallpaper deskCtxOpen/deskMenuPath, Dock contextName/
    // stackOpen -- with NO mutual exclusion: a desktop
    // right-click opened its menu while the top-bar dropdown
    // stayed grown, keyboard-OnDemand and mid-hover, and the
    // next press crossed two live layer surfaces fighting
    // activation/resize. Now exactly one owner at a time:
    // opening any overlay claims ownership here FIRST, which
    // synchronously tells the previous owner to close before
    // the new surface maps. Owners: "menu" | "panel" |
    // "desktop" | "dock". Each owner connects to
    // closeOverlayRequested and closes itself; release is a
    // no-op unless the caller still owns, so a close handler
    // running inside claimOverlay cannot clear the new owner.
    property string overlayOwner: ""
    signal closeOverlayRequested(string owner)
    function claimOverlay(owner) {
        if (overlayOwner === owner) return
        var prev = overlayOwner
        overlayOwner = owner
        // Panel state lives here, so ShellState closes it
        // itself; the other three owners close on the signal.
        if (prev === "panel") openPanel = ""
        else if (prev !== "") closeOverlayRequested(prev)
    }
    function releaseOverlay(owner) {
        if (overlayOwner === owner) overlayOwner = ""
    }
    property string openPanel: ""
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
    property bool locked: false
    // Lock is the central invariant: locking closes every
    // panel; opening while locked is refused (closing stays
    // allowed, so Escape paths never wedge).
    onLockedChanged: if (locked) { closeOverlays(); swipeAccum = 0
                                   systemDialogAction = "" }
    // The only user/logind lock entry. Without PAM there is no
    // honest unlock, so locking is refused outright instead of
    // showing a click-to-unlock fallback anyone could use.
    function requestLock() {
        if (!System.authAvailable) return false
        closeOverlays(); locked = true; return true
    }
    // Look-up word handed from another panel (Launcher) to Search.
    property string pendingSearchText: ""
    // Menu-bar Wi-Fi icon opens Control Centre straight on
    // its Wi-Fi detail (mac grammar), not the main grid:
    // the icon sets pendingCcView, CC consumes it on open
    // (or immediately if already open). "" = main grid.
    property string pendingCcView: ""
    function openControlCentre(view) {
        if (locked) return
        pendingCcView = view || ""
        if (openPanel !== "controlcentre")
            togglePanel("controlcentre")
    }
    function isOpen(id) { return openPanel === id }
    function showPanel(id) { if (!locked) {
        claimOverlay("panel"); openPanel = id } }
    property string _outsideClosedId: ""
    property double _outsideClosedMs: 0
    function togglePanel(id) {
        if (openPanel === id) {
            openPanel = ""; releaseOverlay("panel"); return }
        if (locked) return
        if (id === _outsideClosedId
                && Date.now() - _outsideClosedMs < 350) {
            _outsideClosedId = ""
            return
        }
        // Claim before mapping: closes menu/desktop/Dock
        // context synchronously, never two overlays live.
        claimOverlay("panel")
        openPanel = id
    }
    function closePanel(id, reason) {
        if (openPanel !== id) return
        if (reason === "outside") {
            _outsideClosedId = id
            _outsideClosedMs = Date.now()
        }
        openPanel = ""
        releaseOverlay("panel")
    }
    // Launcher -> Dock drag-to-pin (Pratik Dec 24: "drags
    // app in the dock" did nothing -- the Launcher had no
    // drag source at all, and the two are separate layer
    // surfaces, so the Dock never sees the pointer). The
    // Launcher owns the grab and publishes the dragged app
    // + GLOBAL pointer here; Dock.qml renders the insertion
    // gap/ghost from it and owns the drop (pin + order).
    // dockDropRequested carries the release point; the Dock
    // decides whether it landed on the plate.
    property bool dockDragActive: false
    // Set by Dock.qml's drop handler during the synchronous
    // dockDropRequested emission; the Launcher reads it
    // right after endDockDrag() to decide close-vs-stay.
    property bool dockDropAccepted: false
    property string dockDragExec: ""
    property string dockDragName: ""
    property string dockDragIcon: ""
    property real dockDragGlobalX: -9999
    property real dockDragGlobalY: -9999
    signal dockDropRequested(string exec, real globalX,
                             real globalY)
    function beginDockDrag(exec, name, icon, gx, gy) {
        dockDragExec = exec; dockDragName = name
        dockDragIcon = icon || ""
        dockDragGlobalX = gx; dockDragGlobalY = gy
        dockDragActive = true
    }
    function moveDockDrag(gx, gy) {
        if (!dockDragActive) return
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
        if (drop && exec !== "")
            dockDropRequested(exec, gx, gy)
    }
    function toggleSearch() { togglePanel("search") }
    function toggleLauncher() { togglePanel("launcher") }
    function toggleControlCentre() { togglePanel("controlcentre") }
    function toggleNotifications() { togglePanel("notifications") }
    function toggleWidgets() { togglePanel("widgets") }
    function toggleAccessibility() { togglePanel("accessibility") }
    // Dismiss EVERY overlay family (desktop click-away, lock,
    // menu "close panels"): panel state here, the other three
    // via closeOverlayRequested. Owner cleared first so the
    // owners' releaseOverlay calls are no-ops.
    function closeOverlays() {
        overlayOwner = ""
        if (openPanel !== "") openPanel = ""
        // Notify EVERY family, not only the recorded owner:
        // the Dock window-preview is deliberately not an
        // overlay owner (hover must not close menus), so a
        // prev-only signal left it mapped -- grown surface,
        // input mask and all -- through desktop click-away
        // (Dec 25 crash audit). Every owner's close is
        // idempotent and releaseOverlay is a no-op here
        // (owner already cleared), so this cannot recurse.
        closeOverlayRequested("menu")
        closeOverlayRequested("desktop")
        closeOverlayRequested("dock")
    }
    // System dialog (Restart/Shut Down/Log Out, Dec 23 Mac
    // redesign): "" = closed, else the pending action. The
    // dialog surface (SystemDialog.qml) owns countdown +
    // lock-first execution; this singleton only names it.
    // Never while locked -- the lock surface owns power
    // confirms there. Opening closes every panel.
    property string systemDialogAction: ""
    function requestSystemDialog(action) {
        if (locked) return false
        // Already open: refuse (batch372 F5) -- switching
        // action kept the old countdown and Cancel focus,
        // so Return cancelled the action just asked for.
        if (systemDialogAction !== "") return false
        if (action !== "restart" && action !== "shutdown"
                && action !== "logout") return false
        closeOverlays()
        systemDialogAction = action
        return true
    }
    function closeSystemDialog() { systemDialogAction = "" }
    // Settings > Mouse > Swipe between pages (Theme.mouseSwipePages,
    // shared customize/*): horizontal scrolling inside an open
    // panel pages to the neighbouring panel. WheelHandlers in the
    // panels feed angleDelta.x here; a full notch of travel plus
    // a cooldown keeps trackpad momentum from skipping panels,
    // and vertical scrolling never reaches this (handlers filter
    // on |x| > |y|). No panel open = nothing to page.
    property real swipeAccum: 0
    property double swipeCooldownUntil: 0
    property double swipeLastAt: 0
    function noteHorizontalScroll(deltaX) {
        if (!Theme.mouseSwipePages || locked) return
        var now = Date.now()
        if (now < swipeCooldownUntil) return
        // Partial travel decays: without this, a few stray
        // horizontal ticks minutes apart (or in another panel)
        // summed past the notch and paged out of nowhere.
        if (now - swipeLastAt > 800) swipeAccum = 0
        swipeLastAt = now
        swipeAccum += deltaX
        if (Math.abs(swipeAccum) < 120) return
        var dir = swipeAccum > 0 ? 1 : -1
        swipeAccum = 0
        swipeCooldownUntil = now + 600
        var order = ["search", "launcher", "controlcentre",
                     "notifications", "widgets", "accessibility"]
        var at = order.indexOf(openPanel)
        if (at < 0) return
        openPanel = order[(at + dir + order.length) % order.length]
    }
}
