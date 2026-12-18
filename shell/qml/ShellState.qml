pragma Singleton
import QtQuick
QtObject {
    property bool searchOpen: false
    property bool launcherOpen: false
    property bool controlCentreOpen: false
    property bool notificationsOpen: false
    property bool widgetsOpen: false
    property bool accessibilityOpen: false
    property bool locked: false
    // Look-up word handed from another panel (Launcher) to Search.
    property string pendingSearchText: ""
    function toggleSearch() { searchOpen = !searchOpen; if (searchOpen) { launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleLauncher() { launcherOpen = !launcherOpen; if (launcherOpen) { searchOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleControlCentre() { controlCentreOpen = !controlCentreOpen; if (controlCentreOpen) { searchOpen = false; launcherOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleNotifications() { notificationsOpen = !notificationsOpen; if (notificationsOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleWidgets() { widgetsOpen = !widgetsOpen; if (widgetsOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; accessibilityOpen = false } }
    function toggleAccessibility() { accessibilityOpen = !accessibilityOpen; if (accessibilityOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false } }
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
    function noteHorizontalScroll(deltaX) {
        if (!Theme.mouseSwipePages || locked) return
        var now = Date.now()
        if (now < swipeCooldownUntil) return
        swipeAccum += deltaX
        if (Math.abs(swipeAccum) < 120) return
        var dir = swipeAccum > 0 ? 1 : -1
        swipeAccum = 0
        swipeCooldownUntil = now + 600
        var open = [searchOpen, launcherOpen, controlCentreOpen,
                    notificationsOpen, widgetsOpen,
                    accessibilityOpen]
        var at = -1
        for (var i = 0; i < open.length; ++i)
            if (open[i]) at = i
        if (at < 0) return
        var next = (at + dir + open.length) % open.length
        closeOverlays()
        if (next === 0) searchOpen = true
        else if (next === 1) launcherOpen = true
        else if (next === 2) controlCentreOpen = true
        else if (next === 3) notificationsOpen = true
        else if (next === 4) widgetsOpen = true
        else accessibilityOpen = true
    }
}
