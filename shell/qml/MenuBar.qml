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
            { label: "Search Actions…", action: "search" },
            { sep: true },
            { label: "Report a Problem", enabled: false, detail: "" } ]
        return []
    }
    // app:* actions belong to the focused app (menu compat layer):
    // FocusedApp.invokeAction strips the prefix and broadcasts it to
    // the app (GlassWindow handles close/minimise/zoom/fullscreen/
    // back/undo/redo/about + standard edit actions itself, the rest
    // arrive as menuAction). dbusmenu items carry their dbusId.
    // (polish8: run() previously dropped every app:* action,
    // so File/Edit/Window menu clicks did nothing at all.)
    function run(action, dbusId) {
        if ((action === "restart" || action === "shutdown")
                && win.confirmAction !== action) {
            win.confirmAction = action; return // menu stays open to confirm
        }
        win.confirmAction = ""
        win.openMenu = ""; win.highlight = -1
        if (action === "about") Apps.launchExec("glass-about")
        else if (action === "settings") Apps.launchExec("glass-settings")
        else if (action === "store") Apps.launchExec("glass-store")
        else if (action === "files") Apps.launchExec("glass-files")
        else if (action === "terminal") Apps.launchExec("glass-terminal")
        else if (action === "lock") { ShellState.closeOverlays(); ShellState.locked = true }
        else if (action === "sleep") Apps.launchExec("systemctl suspend")
        else if (action === "restart") Apps.launchExec("systemctl reboot")
        else if (action === "shutdown") Apps.launchExec("systemctl poweroff")
        else if (action === "search") ShellState.toggleSearch()
        else if (action === "launcher") ShellState.toggleLauncher()
        else if (action === "controls") ShellState.toggleControlCentre()
        else if (action === "notifications") ShellState.toggleNotifications()
        else if (action === "widgets") ShellState.toggleWidgets()
        else if (action === "close-panels") ShellState.closeOverlays()
        else if (action === "reload-apps") Apps.reload()
        else if (action && action.startsWith("app:"))
            FocusedApp.invokeAction(action,
                                    dbusId === undefined ? -1 : dbusId)
        else if (action === "appearance"
                 || action === "appearance-light"
                 || action === "appearance-dark") {
            Theme.light = action === "appearance" ? !Theme.light
                        : action === "appearance-light"
            ShellPrefs.setString("appearance/light", Theme.light ? "1" : "0")
        }
    }
    function moveHighlight(dir) {
        var inSub = win.submenu.length > 0
        var items = inSub ? win.submenu : win.itemsFor(win.openMenu)
        if (items.length === 0) return
        var i = inSub ? win.subHighlight : win.highlight
        var found = false
        for (var step = 0; step < items.length; ++step) {
            i = (i + dir + items.length) % items.length
            if (!items[i].sep && items[i].enabled !== false) {
                found = true; break }
        }
        if (!found) i = -1 // all disabled/separators: no highlight
        if (inSub) win.subHighlight = i; else win.highlight = i
    }
    Shortcut { sequence: "Escape"; enabled: win.openMenu !== ""
               onActivated: if (win.submenu.length > 0) {
                                win.submenu = []; win.submenuFor = ""
                                win.subHighlight = -1
                            } else win.closeAll() }
    Shortcut { sequence: "Down"; enabled: win.openMenu !== ""
               onActivated: win.moveHighlight(1) }
    Shortcut { sequence: "Up"; enabled: win.openMenu !== ""
               onActivated: win.moveHighlight(-1) }
    Shortcut { sequence: "Right"; enabled: win.openMenu !== ""
               onActivated: {
                   var it = win.itemsFor(win.openMenu)[win.highlight]
                   if (it && it.submenu) win.openSubmenu(it, win.highlight)
               } }
    Shortcut { sequence: "Left"; enabled: win.submenu.length > 0
               onActivated: { win.submenu = []; win.submenuFor = ""
                              win.subHighlight = -1 } }
    Shortcut { sequence: "Return"; enabled: win.openMenu !== ""
               onActivated: {
                   if (win.submenu.length > 0 && win.subHighlight >= 0) {
                       var sub = win.submenu[win.subHighlight]
                       if (sub && sub.enabled !== false && sub.action)
                           win.run(sub.action, sub.dbusId)
                       return
                   }
                   var it = win.itemsFor(win.openMenu)[win.highlight]
                   if (it && it.submenu) win.openSubmenu(it, win.highlight)
                   else if (it && it.enabled !== false && it.action)
                       win.run(it.action, it.dbusId)
               } }

    Rectangle { anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top; height: 28; color: Theme.chrome
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1
                    color: Theme.hairline } }
    MouseArea { anchors.fill: parent; visible: win.openMenu !== ""
                onClicked: win.closeAll() }
    Row { id: titleRow; anchors.left: parent.left; anchors.leftMargin: 12
          anchors.top: parent.top; height: 28; spacing: 2
        // No traffic lights here: those belong to windows only.
        Repeater { model: win.titles
            Rectangle { id: title; required property string modelData
                width: titleText.implicitWidth + 16; height: 22; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                color: win.openMenu === title.modelData ? Theme.off
                     : titleHover.hovered ? Theme.card : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                Text { id: titleText; anchors.centerIn: parent; text: title.modelData
                       color: Theme.text; font.family: Theme.font; font.pixelSize: 13
                       font.bold: title.modelData === "Vision" || title.modelData === FocusedApp.appName }
                HoverHandler { id: titleHover }
                MouseArea { anchors.fill: parent; hoverEnabled: true
                    onEntered: if (win.openMenu !== "" && win.openMenu !== title.modelData) {
                                   win.openMenu = title.modelData
                                   win.menuX = 12 + title.x
                                   win.highlight = -1 }
                    onClicked: {
                        if (win.openMenu === title.modelData) {
                            win.closeAll()
                        } else {
                            win.openMenu = title.modelData
                            win.menuX = 12 + title.x
                            win.highlight = -1 } } }
            } }
    }
    Rectangle { // injected custom controls for the focused app
        visible: FocusedApp.canBack || FocusedApp.canUndo
        anchors.left: titleRow.right; anchors.leftMargin: 10
        anchors.top: parent.top; anchors.topMargin: 3
        width: customRow.implicitWidth + 18; height: 22; radius: 11
        color: Theme.card; border.color: Theme.hairline; border.width: 1
        Row { id: customRow; anchors.centerIn: parent; spacing: 12
            Text { text: "‹"; font.pixelSize: 16
                   color: FocusedApp.canBack ? Theme.text : Theme.muted
                   MouseArea { anchors.fill: parent; anchors.margins: -5
                       enabled: FocusedApp.canBack
                       onClicked: FocusedApp.invokeAction("app:back", -1) } }
            Text { text: "↶"; font.pixelSize: 13
                   color: FocusedApp.canUndo ? Theme.text : Theme.muted
                   MouseArea { anchors.fill: parent; anchors.margins: -5
                       enabled: FocusedApp.canUndo
                       onClicked: FocusedApp.invokeAction("app:undo", -1) } }
            Text { text: "↷"; font.pixelSize: 13
                   color: FocusedApp.canUndo ? Theme.text : Theme.muted
                   MouseArea { anchors.fill: parent; anchors.margins: -5
                       enabled: FocusedApp.canUndo
                       onClicked: FocusedApp.invokeAction("app:redo", -1) } }
        }
    }
        Row { anchors.right: parent.right; anchors.rightMargin: 14; anchors.top: parent.top; height: 28; spacing: 8
            SystemIcon { name: System.wifiOn ? "wifi" : "wifi-off"; width: 16; height: 16
                anchors.verticalCenter: parent.verticalCenter
                color: System.wifiOn ? Theme.text : Theme.muted
                visible: System.wifiAvailable
                MouseArea { anchors.fill: parent; anchors.margins: -6
                            onClicked: ShellState.toggleControlCentre() } }
            SystemIcon { name: "bluetooth"; width: 15; height: 15
                anchors.verticalCenter: parent.verticalCenter
                color: System.bluetoothOn ? Theme.text : Theme.muted
                visible: System.bluetoothAvailable
                MouseArea { anchors.fill: parent; anchors.margins: -6
                            onClicked: ShellState.toggleControlCentre() } }
            SystemIcon { name: System.volumeMuted ? "sound-mute" : "sound"
                width: 16; height: 16; anchors.verticalCenter: parent.verticalCenter
                color: Theme.text; visible: System.volume >= 0
                MouseArea { anchors.fill: parent; anchors.margins: -6
                            onClicked: ShellState.toggleControlCentre() } }
            SystemIcon { name: "battery"; width: 20; height: 16
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.text; visible: System.battery >= 0 }
            Text { text: System.battery >= 0 ? System.battery + "%" : ""; visible: System.battery >= 0
                   anchors.verticalCenter: parent.verticalCenter
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 13 }
            Rectangle { width: 28; height: 22; radius: 6; anchors.verticalCenter: parent.verticalCenter
                color: hoverSearch.hovered ? Theme.off : "transparent"
                SystemIcon { anchors.centerIn: parent; name: "search"
                       width: 16; height: 16; color: Theme.text }
                HoverHandler { id: hoverSearch }
                MouseArea { anchors.fill: parent; onClicked: ShellState.toggleSearch() } }
            Rectangle { width: 28; height: 22; radius: 6; anchors.verticalCenter: parent.verticalCenter
                color: hoverControlCentre.hovered ? Theme.off : "transparent"
                SystemIcon { anchors.centerIn: parent; name: "control-centre"
                       width: 16; height: 16; color: Theme.text }
                HoverHandler { id: hoverControlCentre }
                MouseArea { anchors.fill: parent; onClicked: ShellState.toggleControlCentre() } }
            Rectangle { width: 28; height: 22; radius: 6; anchors.verticalCenter: parent.verticalCenter
                color: hoverWidgets.hovered ? Theme.off : "transparent"
                SystemIcon { anchors.centerIn: parent; name: "widgets"
                       width: 16; height: 16; color: Theme.text }
                HoverHandler { id: hoverWidgets }
                MouseArea { anchors.fill: parent; onClicked: ShellState.toggleWidgets() } }
            Text { text: "Focus"; visible: Notifications.focusMode
                   anchors.verticalCenter: parent.verticalCenter
                   color: Theme.accent; font.family: Theme.font; font.pixelSize: 13; font.bold: true
                   MouseArea { anchors.fill: parent; onClicked: ShellState.toggleNotifications() } }
            // Clock click opens Notification Centre (macOS-first). The
            // badge counts centre items; referencing Notifications here
            // also instantiates the singleton (and its D-Bus server)
            // at shell startup.
            Row { spacing: 5; anchors.verticalCenter: parent.verticalCenter
                Rectangle { width: 16; height: 16; radius: 8; color: Theme.accent
                            visible: Notifications.count > 0
                            anchors.verticalCenter: parent.verticalCenter
                    Text { anchors.centerIn: parent; color: "white"
                           text: Notifications.count > 9 ? "9+" : Notifications.count
                           font.family: Theme.font; font.pixelSize: 10; font.bold: true } }
                Text { id: clock; color: Theme.text; font.family: Theme.font; font.pixelSize: 13
                       anchors.verticalCenter: parent.verticalCenter
                       function tick() { text = Qt.formatDateTime(new Date(), "ddd d MMM  h:mm AP") }
                       Component.onCompleted: tick()
                       Timer { interval: 10000; running: true; repeat: true; onTriggered: clock.tick() }
                       MouseArea { anchors.fill: parent
                                   onClicked: ShellState.toggleNotifications() } } }
        }
    GlassPanel { id: menuPanel
        visible: win.openMenu !== "" || opacity > 0.01
        x: Math.max(6, Math.min(win.menuX, win.width - width - 6)); y: 32
        width: 264; height: menuCol.implicitHeight + 12; radius: 14
        color: Theme.glassStrong
        opacity: win.openMenu !== "" ? 1 : 0
        scale: win.openMenu !== "" ? 1 : 0.97
        transformOrigin: Item.TopLeft
        Behavior on x { SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.1 } }
        Behavior on height { SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.1 } }
        Behavior on opacity { NumberAnimation {
            duration: win.openMenu !== "" ? Theme.popInMs : Theme.popOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        // Sliding highlight pill (one pill glides between rows).
        Rectangle { x: 6; width: menuPanel.width - 12; height: 28; radius: 6
            color: Theme.accent
            y: 6 + win.itemY(win.itemsFor(win.shownMenu),
                              Math.max(0, win.highlight))
            opacity: win.openMenu !== "" && win.highlight >= 0
                     && win.itemsFor(win.shownMenu)[win.highlight]
                     && !win.itemsFor(win.shownMenu)[win.highlight].sep
                     && win.itemsFor(win.shownMenu)[win.highlight].enabled !== false
                     ? 1 : 0
            Behavior on y { SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.1 } }
