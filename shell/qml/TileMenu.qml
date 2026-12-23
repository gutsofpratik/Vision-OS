// NO pragma ComponentBehavior: Bound here (hover segfault class).
import QtQuick
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Tile menu for foreign windows (Pratik Dec 23: the prototype
// Columns3 align icon on the windows). The native decoration's
// Columns3 button fires the glass-tile-menu KWin action; the
// tile manager reports the button anchor and FocusedApp flips
// tileMenuOpen -- this persistent full-output Overlay surface
// (Dec 23 panel lesson: no Loader) shows the same Tile menu
// first-party windows open from their titlebar button:
// Minimise/Zoom/Fill/Centre/Full Screen/Tile submenu/Return/
// Close, checkmark + Restore state from the tile manager.
// Rows dispatch through FocusedApp.invokeAction, the same
// compositor verbs as Window > Tile.
Window {
    id: win
    objectName: "tilemenu"
    visible: FocusedApp.tileMenuOpen
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: Screen.width; height: Screen.height
    title: qsTr("Tile window")

    function tileSubmenu() {
        const zones = [
            ["left", qsTr("Left half"), "⌃⌥←"],
            ["right", qsTr("Right half"), "⌃⌥→"],
            ["third-l", qsTr("Left third"), ""],
            ["third-c", qsTr("Centre third"), ""],
            ["third-r", qsTr("Right third"), ""],
            ["tl", qsTr("Top-left quarter"), ""],
            ["tr", qsTr("Top-right quarter"), ""],
            ["bl", qsTr("Bottom-left quarter"), ""],
            ["br", qsTr("Bottom-right quarter"), ""],
            ["fill", qsTr("Fill"), "⌃⌥↑"],
            ["center", qsTr("Centre"), ""] ]
        const items = zones.map(z => ({
            label: z[1], id: "tile-" + z[0], shortcut: z[2],
            checked: FocusedApp.tileZone === z[0] }))
        items.push({ separator: true })
        items.push({ label: qsTr("Pair with previous app"),
                     id: "tile-pair" })
        items.push({ label: qsTr("Restore previous size"),
                     id: "tile-restore",
                     enabled: FocusedApp.tileHasPrev })
        return items
    }
    function menuModel() {
        return [
            { label: qsTr("Minimise"), id: "minimise" },
            { label: qsTr("Zoom"), id: "zoom" },
            { label: qsTr("Fill"), id: "tile-fill",
              shortcut: "⌃⌥↑" },
            { label: qsTr("Centre"), id: "tile-center" },
            { label: FocusedApp.windowFullScreen
                  ? qsTr("Exit Full Screen")
                  : qsTr("Full Screen"), id: "fullscreen" },
            { label: qsTr("Tile"), id: "tile",
              submenu: win.tileSubmenu() },
            { separator: true },
            { label: qsTr("Return to Previous Position"),
              id: "tile-restore",
              enabled: FocusedApp.tileHasPrev },
            { separator: true },
            { label: qsTr("Close Window"), id: "close",
              danger: true } ]
    }
    onVisibleChanged: {
        if (!win.visible) return
        menu.model = win.menuModel()
        menu.openAt(FocusedApp.tileMenuX, FocusedApp.tileMenuY)
        win.requestActivate()
    }
    onActiveChanged: if (!win.active && win.visible)
                         FocusedApp.closeTileMenu()
    GlassUI.GlassContextMenu {
        id: menu
        model: win.menuModel()
        onTriggered: (index, id) => {
            FocusedApp.closeTileMenu()
            FocusedApp.invokeAction("app:" + id, -1)
        }
        onDismissed: FocusedApp.closeTileMenu()
    }
}
