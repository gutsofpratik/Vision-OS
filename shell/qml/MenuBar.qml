pragma ComponentBehavior: Bound
import QtQuick
import QtQml // Timer/Connections/Shortcut live in QtQml
import QtQuick.Window
import GlassShell
// Menu bar compatibility layer (Pratik Dec 18): titles follow the
// FOCUSED app like macOS -- Vision system menu (Vision only;
// full name lives only in About), then the app name
// (About/Settings/Quit for THAT app), then its File/Edit/View/Window/
// Help menus from FocusedApp (Glass publish / dbusmenu / first-run
// profile), plus injected back/undo custom controls. Tracking menus
// (mac grammar): click a title to open,
// hover across titles to track, click again / click away / Escape to close,
// arrow keys + Return when the surface has keyboard focus. Every item runs
// a real shell action or is honestly disabled with the reason on its right
// (the shell cannot inject Edit/Window commands into foreign apps).
// The surface grows downward while a menu is open; exclusive zone stays
// 28px (main.cpp), so the dropdown floats over app content like macOS.
Window {
    id: win
    objectName: "menubar"; visible: false
    // Stay expanded while the exit fade runs (opacity > 0.01): binding
    // height to openMenu alone collapsed to 28px instantly and the
    // fade happened off-window.
    height: win.openMenu !== "" || menuPanel.opacity > 0.01
            ? Math.max(28 + menuPanel.height,
                       submenuPanel.opacity > 0.01
                       ? submenuPanel.y + submenuPanel.height : 0) + 10 : 28
    color: "transparent"
    flags: Qt.FramelessWindowHint
    property string openMenu: ""
    // Retained for the exit fade: itemsFor("") is empty, so rendering
    // from openMenu blanked + shrank the panel as it faded.
    property string lastMenu: ""
    readonly property string shownMenu: win.openMenu !== ""
                                        ? win.openMenu : win.lastMenu
    property var lastSubmenu: []
    readonly property var shownSubmenu: win.submenu.length > 0
                                        ? win.submenu : win.lastSubmenu
    property real menuX: 14
    property int highlight: -1
    readonly property var titles: {
        var t = ["Vision", FocusedApp.appName]
        var menus = FocusedApp.menus
        for (var i = 0; i < menus.length; ++i)
            if (t.indexOf(menus[i].title) < 0) t.push(menus[i].title)
        return t
    }
    property string confirmAction: ""
    // Submenu (mac grammar: only where a real choice group exists --
    // Appearance, Panels). Hover/Right opens, Left/Esc closes first.
    property var submenu: []
    property string submenuFor: ""
    property int subHighlight: -1
    property real submenuY: 32
    onOpenMenuChanged: { if (win.openMenu !== "")
                             win.lastMenu = win.openMenu
                         win.submenu = []; win.submenuFor = ""
                         win.subHighlight = -1 }
    onSubmenuChanged: if (win.submenu.length > 0)
                          win.lastSubmenu = win.submenu
    function itemY(items, idx) {
        var y = 0
        for (var i = 0; i < idx && i < items.length; ++i)
            y += items[i].sep ? 9 : 28
        return y
    }
    function openSubmenu(item, idx) {
        win.submenu = item.submenu || []
        win.submenuFor = item.label || ""
        win.subHighlight = -1
        win.submenuY = 32 + 6 + win.itemY(win.itemsFor(win.openMenu), idx)
    }
    function openSubmenuFor(label) {
        var items = win.itemsFor(win.openMenu)
        for (var i = 0; i < items.length; ++i)
            if (items[i].label === label && items[i].submenu) {
                win.highlight = i; win.openSubmenu(items[i], i); return
            }
    }
    function closeAll() { win.openMenu = ""; win.highlight = -1
                          win.confirmAction = "" }

    function itemsFor(name) {
        if (name === "Vision") return [
            { label: "About Vision", action: "about" },
            { sep: true },
            { label: "Settings…", action: "settings" },
            { label: "App Store…", action: "store" },
            { label: "Appearance", submenu: [
                { label: "Light", action: "appearance-light",
                  checked: Theme.light },
                { label: "Dark", action: "appearance-dark",
                  checked: !Theme.light } ] },
            { sep: true },
            { label: "Lock Screen", action: "lock" },
            { label: "Sleep", action: "sleep" },
            { label: win.confirmAction === "restart" ? "Confirm Restart" : "Restart…", action: "restart" },
            { label: win.confirmAction === "shutdown" ? "Confirm Shut Down" : "Shut Down…", action: "shutdown" } ]
        if (name === FocusedApp.appName && name !== "Vision") return [
            { label: "About " + FocusedApp.appName, action: "app:about",
              enabled: FocusedApp.isGlass,
              detail: FocusedApp.isGlass ? "" : "In the app" },
            { sep: true },
            { label: FocusedApp.appName + " Settings…", action: "app-settings" },
            { sep: true },
            { label: "Hide " + FocusedApp.appName, enabled: false, detail: "" },
            { label: "Quit " + FocusedApp.appName, action: "app:close",
              enabled: FocusedApp.isGlass,
              detail: FocusedApp.isGlass ? "" : "In the app" } ]
        var focused = FocusedApp.menus
        for (var i = 0; i < focused.length; ++i)
            if (focused[i].title === name) return focused[i].items
        if (name === "File") return [
            { label: "Open Files", action: "files" },
            { label: "Open Terminal", action: "terminal" },
            { label: "Open Launcher", action: "launcher" },
            { sep: true },
            { label: "Reload App List", action: "reload-apps" } ]
        if (name === "Edit") return [
            { label: "Undo", enabled: false, detail: "" },
            { label: "Redo", enabled: false, detail: "" },
            { sep: true },
            { label: "Cut", enabled: false, detail: "" },
            { label: "Copy", enabled: false, detail: "" },
            { label: "Paste", enabled: false, detail: "" },
            { sep: true },
            { label: "Search…", action: "search" } ]
        if (name === "View") return [
            { label: "Panels", submenu: [
                { label: "Search", action: "search",
                  checked: ShellState.searchOpen },
                { label: "Launcher", action: "launcher",
                  checked: ShellState.launcherOpen },
                { label: "Control Centre", action: "controls",
                  checked: ShellState.controlCentreOpen },
                { label: "Notification Centre", action: "notifications",
                  checked: ShellState.notificationsOpen },
                { label: "Widgets", action: "widgets",
                  checked: ShellState.widgetsOpen } ] },
            { sep: true },
            { label: "Light Appearance", action: "appearance",
              checked: Theme.light } ]
        if (name === "Window") return [
            { label: "Minimise", enabled: false, detail: "" },
            { label: "Zoom", enabled: false, detail: "" },
            { label: "Full Screen", enabled: false, detail: "" },
            { sep: true },
            { label: "Close Shell Panels", action: "close-panels" } ]
        if (name === "Help") return [
            { label: "About Vision", action: "about" },
