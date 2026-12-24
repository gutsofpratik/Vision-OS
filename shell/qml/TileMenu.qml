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
                     enabled: FocusedApp.tileHasPrev,
                     description: FocusedApp.tileHasPrev ? ""
                         : qsTr("No previous position") })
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
              enabled: FocusedApp.tileHasPrev,
              description: FocusedApp.tileHasPrev ? ""
                  : qsTr("No previous position") },
            { separator: true },
            { label: qsTr("Close Window"), id: "close",
              danger: true } ]
    }
    // Snapshot of the state the open menu was built from
    // (batch377 F1): FocusedApp NOTIFYs every property through
    // the single changed() signal, so compare, don't assume.
    property int _lastX: 0
    property int _lastY: 0
    property string _lastZone: ""
    property bool _lastHasPrev: false
    property bool _lastFullScreen: false
    function _remember() {
        win._lastX = FocusedApp.tileMenuX
        win._lastY = FocusedApp.tileMenuY
        win._lastZone = FocusedApp.tileZone
        win._lastHasPrev = FocusedApp.tileHasPrev
        win._lastFullScreen = FocusedApp.windowFullScreen
    }
    onVisibleChanged: {
        if (!win.visible) return
        win._remember()
        menu.model = win.menuModel()
        menu.openAt(FocusedApp.tileMenuX, FocusedApp.tileMenuY)
        win.requestActivate()
    }
    // While open, a second Columns3 click on another window
    // (new anchor) or a state flip (zone/hasPrev/fullScreen)
    // must rebuild + re-anchor: visible never toggles, so
    // onVisibleChanged alone showed the old window's menu at
    // the old place while invokeAction acted on the new one.
    // A pure state flip keeps the highlight; a new anchor
    // resets it, like a fresh open.
    Connections {
        target: FocusedApp
        function onChanged() {
            if (!win.visible || !FocusedApp.tileMenuOpen) return
            const anchorMoved = FocusedApp.tileMenuX !== win._lastX
                             || FocusedApp.tileMenuY !== win._lastY
            if (!anchorMoved
                    && FocusedApp.tileZone === win._lastZone
                    && FocusedApp.tileHasPrev === win._lastHasPrev
                    && FocusedApp.windowFullScreen
                       === win._lastFullScreen)
                return
            const keep = anchorMoved ? -1 : menu.currentIndex
            win._remember()
            menu.model = win.menuModel()
            menu.openAt(FocusedApp.tileMenuX, FocusedApp.tileMenuY)
            if (keep >= 0 && menu.entryEnabled(keep))
                menu.currentIndex = keep
            win.requestActivate()
        }
    }
    // Deactivation dismisses through the menu so _shown resets
    // and dismissed fires (closeTileMenu alone left both stale).
    onActiveChanged: if (!win.active && win.visible) {
        if (menu.shown) menu.close()
        else FocusedApp.closeTileMenu()
    }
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
