import QtQuick
import GlassShell
// Root: each child is a layer-shell Window configured in main.cpp by objectName.
Item {
    Wallpaper { id: wallpaper }
    MenuBar { id: menuBar }
    Dock { id: dock }
    SearchOverlay {}
    Launcher {}
    ControlCentre {}
    NotificationCentre {}
    WidgetsPanel {}
    BannerToasts {}
    LockScreen { id: lockScreen }
    // Screenshot QA only: ShellPrefs qa/surface (+ qa/light, qa/menu,
    // qa/dock-pointer) opens one surface at startup so the GLASS_SCREENSHOT
    // hook can capture it enlarged. Unset in normal sessions; opening a
    // panel is all it can do.
    Component.onCompleted: {
        if (ShellPrefs.getString("qa/light", "") === "1") Theme.light = true
        var surface = ShellPrefs.getString("qa/surface", "")
        if (surface === "search") ShellState.searchOpen = true
        else if (surface === "launcher") ShellState.launcherOpen = true
        else if (surface === "controlcentre") ShellState.controlCentreOpen = true
        else if (surface === "notifications") ShellState.notificationsOpen = true
        else if (surface === "widgets") ShellState.widgetsOpen = true
        else if (surface === "lock") ShellState.locked = true
        var menu = ShellPrefs.getString("qa/menu", "")
        if (menu !== "") { menuBar.openMenu = menu; menuBar.menuX = 74; menuBar.y = 40 }
        var submenu = ShellPrefs.getString("qa/menu-submenu", "")
        if (submenu !== "") menuBar.openSubmenuFor(submenu)
        if (surface !== "" || menu !== "") {
            // Plain-window fallback has no anchors to size these surfaces.
            menuBar.width = 1600
            wallpaper.width = 1600; wallpaper.height = 1000
            lockScreen.width = 1600; lockScreen.height = 1000
        }
        var pointer = ShellPrefs.getString("qa/dock-pointer", "")
        if (pointer !== "") dock.pointerX = parseFloat(pointer)
    }
}
