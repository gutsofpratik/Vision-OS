pragma Singleton
import QtQuick
// Self-import: without it Theme resolves to GlassUI's Theme in
// the linter (no mouseSwipePages there); ours is GlassShell's.
import GlassShell
QtObject {
    property bool searchOpen: false
    property bool launcherOpen: false
    property bool controlCentreOpen: false
    property bool notificationsOpen: false
    property bool widgetsOpen: false
    property bool accessibilityOpen: false
    property bool locked: false
    // Lock is the central invariant, not each caller's job: some
    // lock paths closed overlays first and some did not, so a
    // panel could stay open under (same layer as) the lock
    // surface and reappear, still focused, after unlock. Locking
    // now always closes every panel and drops any half-finished
    // swipe; toggles below refuse to OPEN while locked (closing
    // stays allowed, so Escape paths never wedge).
    onLockedChanged: if (locked) { closeOverlays(); swipeAccum = 0 }
    // The only user/logind lock entry. Without PAM there is no
    // honest unlock, so locking is refused outright instead of
    // showing a click-to-unlock fallback anyone could use.
    // (qa/surface=lock in Main.qml sets locked directly for
    // screenshot capture only; it cannot unlock either.)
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
        if (!controlCentreOpen) toggleControlCentre()
    }
    function toggleSearch() { if (locked && !searchOpen) return; searchOpen = !searchOpen; if (searchOpen) { launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleLauncher() { if (locked && !launcherOpen) return; launcherOpen = !launcherOpen; if (launcherOpen) { searchOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleControlCentre() { if (locked && !controlCentreOpen) return; controlCentreOpen = !controlCentreOpen; if (controlCentreOpen) { searchOpen = false; launcherOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleNotifications() { if (locked && !notificationsOpen) return; notificationsOpen = !notificationsOpen; if (notificationsOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleWidgets() { if (locked && !widgetsOpen) return; widgetsOpen = !widgetsOpen; if (widgetsOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; accessibilityOpen = false } }
    function toggleAccessibility() { if (locked && !accessibilityOpen) return; accessibilityOpen = !accessibilityOpen; if (accessibilityOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false } }
    function closeOverlays() { searchOpen = launcherOpen = controlCentreOpen = notificationsOpen = widgetsOpen = accessibilityOpen = false }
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
        // No array alloc per wheel tick (trackpad momentum
        // fires these in bursts).
        var at = searchOpen ? 0 : launcherOpen ? 1
            : controlCentreOpen ? 2 : notificationsOpen ? 3
            : widgetsOpen ? 4 : accessibilityOpen ? 5 : -1
        if (at < 0) return
        var next = (at + dir + 6) % 6
        closeOverlays()
        if (next === 0) searchOpen = true
        else if (next === 1) launcherOpen = true
        else if (next === 2) controlCentreOpen = true
        else if (next === 3) notificationsOpen = true
        else if (next === 4) widgetsOpen = true
        else accessibilityOpen = true
    }
}
