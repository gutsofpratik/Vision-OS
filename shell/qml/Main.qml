import QtQuick
import QtQml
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
    AccessibilityPanel {}
    BannerToasts {}
    LockScreen { id: lockScreen }
    // Shared personalisation (Settings writes ~/.config/GlassOS/
    // glass-ui.conf; ShellPrefs watches it): appearance, accent, glass
    // strength and a11y comfort apply to the shell live, no restart.
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function applyShared() {
        Theme.light = ShellPrefs.appearanceLight()
        var accent = String(ShellPrefs.sharedGet("appearance/accent", ""))
        if (accent !== "") Theme.accent = accent
        var alpha = Number(ShellPrefs.sharedGet("appearance/glassAlpha", 0.55))
        if (alpha > 0) Theme.glassAlpha = Math.min(0.95, Math.max(0.1, alpha))
        Theme.reduceMotion = asBool(
            ShellPrefs.sharedGet("a11y/reduceMotion", ""),
            ShellPrefs.getString("a11y/reduce-motion", "0") === "1")
        Theme.reduceTransparency = asBool(
            ShellPrefs.sharedGet("a11y/reduceTransparency", ""),
            ShellPrefs.getString("a11y/reduce-transparency", "0") === "1")
        // Settings > Accessibility > Display (a11y/*) and
        // Appearance (customize/appearance-*): shell-wide, live.
        Theme.increaseContrast = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-display-increase-contrast", ""), false)
        Theme.differentiateWithoutColour = asBool(
            ShellPrefs.sharedGet(
                "a11y/a11y-display-differentiate-without-colour", ""),
            false)
        Theme.reduceFlashing = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-display-reduce-flashing-lights", ""), false)
        var style = String(ShellPrefs.sharedGet(
            "customize/appearance-icon-widget-style", "Default"))
        Theme.iconWidgetStyle = ["Dark", "Clear", "Tinted"]
                .indexOf(style) >= 0 ? style : "Default"
        Theme.tintWithWallpaper = asBool(ShellPrefs.sharedGet(
            "customize/appearance-tint-windows-with-wallpaper-colour",
            ""), true)
        var sidebar = String(ShellPrefs.sharedGet(
            "customize/appearance-sidebar-icon-size", "Medium"))
        Theme.sidebarIconSize = sidebar === "Small" ? 14
            : sidebar === "Large" ? 18 : 16
        Theme.scrollBars = String(ShellPrefs.sharedGet(
            "customize/appearance-show-scroll-bars", "Automatic"))
        Theme.scrollBarClick = String(ShellPrefs.sharedGet(
            "customize/appearance-click-in-the-scroll-bar-to",
            "Jump to the next page"))
        // Full Keyboard Access (Accessibility > Keyboard) and
        // Keyboard navigation (Keyboard pane) both turn on Tab
        // access to shell panels/controls + the strong focus ring.
        Theme.keyboardNavigation = asBool(ShellPrefs.sharedGet(
            "customize/keyboard-keyboard-navigation", ""), false)
            || asBool(ShellPrefs.sharedGet(
                "a11y/a11y-keyboard-full-keyboard-access", ""), false)
        Theme.dwellControl = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-pointer-dwell-control", ""), false)
        Theme.autoPlayAnimated = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-display-auto-play-animated-images", ""), true)
        Theme.tintColour = Theme.tintWithWallpaper
            ? ShellPrefs.wallpaperAverageColour(Theme.light)
            : "transparent"
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { applyShared() } }
    // Screenshot QA only: ShellPrefs qa/surface (+ qa/light, qa/menu,
    // qa/dock-pointer) opens one surface at startup so the GLASS_SCREENSHOT
    // hook can capture it enlarged. Unset in normal sessions; opening a
    // panel is all it can do.
    Component.onCompleted: {
        applyShared()
        System.playEarcon("startup")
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
