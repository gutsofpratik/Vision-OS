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
    function toggleSearch() { searchOpen = !searchOpen; if (searchOpen) { launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleLauncher() { launcherOpen = !launcherOpen; if (launcherOpen) { searchOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleControlCentre() { controlCentreOpen = !controlCentreOpen; if (controlCentreOpen) { searchOpen = false; launcherOpen = false; notificationsOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleNotifications() { notificationsOpen = !notificationsOpen; if (notificationsOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; widgetsOpen = false; accessibilityOpen = false } }
    function toggleWidgets() { widgetsOpen = !widgetsOpen; if (widgetsOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; accessibilityOpen = false } }
    function toggleAccessibility() { accessibilityOpen = !accessibilityOpen; if (accessibilityOpen) { searchOpen = false; launcherOpen = false; controlCentreOpen = false; notificationsOpen = false; widgetsOpen = false } }
    function closeOverlays() { searchOpen = launcherOpen = controlCentreOpen = notificationsOpen = widgetsOpen = accessibilityOpen = false }
}
