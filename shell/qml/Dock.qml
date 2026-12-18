pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
// Prototype Dock: floating clear-glass plate centred at the bottom,
// real app icons, separator before Downloads/Trash, running dots,
// warped-ruler magnification upward from a fixed plate (Dec 16 rule:
// plate height/top/bottom never move). Pixel centring: plate 64px,
// icon 46px => 9px top and bottom gaps exactly, dot in the bottom gap.
Window {
    id: win
    objectName: "dock"; visible: false; color: "transparent"
    flags: Qt.FramelessWindowHint
    width: 29 + (win.entries.length + 2) * 60
    // Surface grows upward (bottom-anchored) for the context menu;
    // plate stays glued to the bottom edge, never moves on screen.
    height: win.contextName !== "" ? 232 : 112
    Behavior on height { SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    property real pointerX: -9999
    property string hoverLabel: ""
    property real hoverCentre: 0
    // Right-click context menu (mac Dock grammar): Open + honest
    // running state. No pin/quit fakes -- no backend for either yet.
    property string contextName: ""
    property string contextExec: ""
    property bool contextRunning: false
    property real contextCentre: 0
    function openContext(name, exec, running, centre) {
        win.contextName = name; win.contextExec = exec
        win.contextRunning = running; win.contextCentre = centre
        win.hoverLabel = ""
    }
    function closeContext() { win.contextName = "" }
    // QA only (sandbox has no installed Glass apps / icon theme): when
    // qa/icon-dir points at the MacTahoe tree, show the pinned set with
    // those icons so the desktop can be screenshot-judged. Inert in a
    // real session, where Apps.dock resolves installed apps + theme.
    readonly property string qaIconDir: ShellPrefs.getString("qa/icon-dir", "")
    readonly property var qaPinned: [
        { name: "Files", icon: "places/scalable/folder-blue.svg" },
        { name: "Settings", icon: "apps/scalable/preferences-system.svg" },
        { name: "Terminal", icon: "apps/scalable/utilities-terminal.svg" },
        { name: "Text Editor", icon: "apps/scalable/accessories-text-editor.svg" },
        { name: "Calculator", icon: "apps/scalable/accessories-calculator.svg" },
        { name: "Photos", icon: "apps/scalable/org.gnome.Loupe.svg" },
        { name: "Store", icon: "apps/scalable/synaptic.svg" },
        { name: "Activity Monitor", icon: "apps/scalable/utilities-system-monitor.svg" } ]
    readonly property var entries: Apps.dock.length > 0 ? Apps.dock
        : (win.qaIconDir !== "" ? win.qaPinned.map(function(p) {
               return { name: p.name, exec: "", running: p.name === "Files",
                        icon: win.qaIconDir + "/" + p.icon } }) : [])
    function scaleFor(centreX) {
        var d = centreX - win.pointerX
        return 1 + 0.38 * Math.exp(-(d / 86) * (d / 86))
    }
    function cellCentre(index) {
        return plate.width / 2 - row.width / 2 + index * 60 + 26
    }
    function stackCentre(index) {
        return plate.width / 2 - row.width / 2 + win.entries.length * 60 + 17
               + index * 60 + 26
    }
    function stackIcon(name) {
        if (win.qaIconDir !== "" && Apps.dock.length === 0)
            return "file://" + win.qaIconDir + "/places/scalable/"
                   + (name === "Trash" ? "user-trash.svg" : "folder-download.svg")
        return "file:///usr/share/icons/MacTahoe/places/scalable/"
               + (name === "Trash"
                  ? (Theme.light ? "user-trash.svg" : "user-trash-dark.svg")
                  : "folder-download.svg")
    }
    Timer { interval: 3000; running: true; repeat: true
            onTriggered: Apps.refreshRunning() }
    Rectangle { visible: opacity > 0.01
        opacity: win.hoverLabel !== "" && win.contextName === "" ? 1 : 0
        scale: win.hoverLabel !== "" ? 1 : 0.94
        transformOrigin: Item.Bottom
        Behavior on opacity { NumberAnimation { duration: 140
            easing.type: Easing.OutQuint } }
        Behavior on scale { SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.002 } }
        x: Math.max(2, Math.min(win.hoverCentre - width / 2, win.width - width - 2))
        Behavior on x { SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.1 } }
        y: plate.y - 32; width: tipText.implicitWidth + 20; height: 24; radius: 12
        color: Theme.glassStrong; border.color: Theme.hairline; border.width: 1
        Text { id: tipText; anchors.centerIn: parent; text: win.hoverLabel
               color: Theme.text; font.family: Theme.font; font.pixelSize: 12 } }
    GlassPanel { id: plate
        anchors.left: parent.left; anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 4; anchors.rightMargin: 4; anchors.bottomMargin: 8
        height: 64; radius: 20; color: Theme.chrome
        HoverHandler { id: plateHover
            // Plate coords, same space as cellCentre()/stackCentre():
            // adding plate.x shifted the magnification peak 4px right.
            onPointChanged: win.pointerX = point.position.x
            onHoveredChanged: if (!hovered) { win.pointerX = -9999
                                              win.hoverLabel = "" } }
        Row { id: row; anchors.centerIn: parent; spacing: 8
            Repeater { model: win.entries
                delegate: Item { id: cell; required property var modelData
                    required property int index
                    width: 52; height: 48
                    Rectangle { anchors.centerIn: parent
                        width: 46; height: 46; radius: 12
                        color: iconImg.status === Image.Error
                               || !cell.modelData.icon
                               ? Theme.off : "transparent"
                        scale: win.scaleFor(win.cellCentre(cell.index))
                               * (cellMouse.pressed ? 0.92 : 1.0)
                        transformOrigin: Item.Bottom
                        Behavior on scale { SpringAnimation {
                            spring: Theme.springSnap
                            damping: Theme.springDamping; epsilon: 0.002 } }
                        Text { anchors.centerIn: parent
                               text: cell.modelData.name.charAt(0)
                               visible: iconImg.status === Image.Error || !cell.modelData.icon
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 18; font.bold: true }
                        Image { id: iconImg; anchors.centerIn: parent
                                width: 46; height: 46
                                source: cell.modelData.icon
                                        ? "file://" + cell.modelData.icon : ""
                                sourceSize.width: 92; sourceSize.height: 92 }
                        Rectangle { width: 4; height: 4; radius: 2
                            color: Theme.text; opacity: 0.85
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: -6
                            visible: cell.modelData.running === true }
