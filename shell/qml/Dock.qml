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
                        MouseArea { id: cellMouse; anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onEntered: { win.hoverLabel = cell.modelData.name
                                win.hoverCentre = win.cellCentre(cell.index)
                                                  + plate.x }
                            // Clear in gaps/separator, not only on plate
                            // exit (tooltip stuck). Guarded so entering
                            // the next icon first is not undone.
                            onExited: if (win.hoverLabel
                                          === cell.modelData.name)
                                          win.hoverLabel = "" 
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton)
                                    win.openContext(cell.modelData.name,
                                        cell.modelData.exec || "",
                                        cell.modelData.running === true,
                                        win.cellCentre(cell.index) + plate.x)
                                else { win.closeContext()
                                    if (cell.modelData.exec)
                                        Apps.launchExec(cell.modelData.exec) } } }
                    }
                }
            }
            Rectangle { width: 1; height: 40; color: Theme.hairline
                        anchors.verticalCenter: parent.verticalCenter }
            Repeater { model: ["Downloads", "Trash"]
                delegate: Item { id: stackCell; required property string modelData
                    required property int index; width: 52; height: 48
                    Rectangle { anchors.centerIn: parent
                        width: 46; height: 46; radius: 12
                        color: stackIcon.status === Image.Error
                               ? Theme.off : "transparent"
                        Image { id: stackIcon; anchors.centerIn: parent
                                width: 46; height: 46
                                source: win.stackIcon(stackCell.modelData)
                                sourceSize.width: 92; sourceSize.height: 92 }
                        Text { anchors.centerIn: parent
                               text: stackCell.modelData.charAt(0)
                               color: Theme.text
                               visible: stackIcon.status === Image.Error
                               font.family: Theme.font; font.pixelSize: 18 }
                        scale: win.scaleFor(win.stackCentre(stackCell.index))
                               * (stackMouse.pressed ? 0.92 : 1.0)
                        transformOrigin: Item.Bottom
                        Behavior on scale { SpringAnimation {
                            spring: Theme.springSnap
                            damping: Theme.springDamping; epsilon: 0.002 } }
                        MouseArea { id: stackMouse; anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onEntered: { win.hoverLabel = stackCell.modelData
                                win.hoverCentre =
                                    win.stackCentre(stackCell.index) + plate.x }
                            onExited: if (win.hoverLabel
                                          === stackCell.modelData)
                                          win.hoverLabel = "" 
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton)
                                    win.openContext(stackCell.modelData,
                                        "glass-files", false,
                                        win.stackCentre(stackCell.index)
                                        + plate.x)
                                else { win.closeContext()
                                       Apps.launchExec("glass-files") } } }
                    }
                }
            }
        }
    }

    // Context menu panel above the plate, spring in, Esc closes.
    GlassPanel { id: contextPanel
        visible: opacity > 0.01
        opacity: win.contextName !== "" ? 1 : 0
        scale: win.contextName !== "" ? 1 : 0.96
        transformOrigin: Item.Bottom
        Behavior on opacity { NumberAnimation { duration: Theme.popInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        width: 200; height: contextCol.implicitHeight + 12; radius: 14
        color: Theme.glassStrong
        x: Math.max(2, Math.min(win.contextCentre - width / 2,
                                win.width - width - 2))
        Behavior on x { SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.1 } }
        y: plate.y - height - 10
        Column { id: contextCol; anchors.left: parent.left
                 anchors.right: parent.right; anchors.top: parent.top
                 anchors.margins: 6; spacing: 0
            Text { text: win.contextName; color: Theme.muted
                   leftPadding: 10; topPadding: 4; bottomPadding: 4
                   font.family: Theme.font; font.pixelSize: 11
                   font.bold: true }
            Repeater { model: [
                    { label: win.contextRunning ? "Open" : "Open",
                      action: "open" },
                    { label: win.contextRunning ? "Running" : "Not running",
                      action: "", enabled: false } ]
                Item { id: ctxItem; required property var modelData
                    width: contextCol.width; height: 28
                    Rectangle { anchors.fill: parent; radius: 6
                        color: ctxHover.hovered
                               && ctxItem.modelData.enabled !== false
                               ? Theme.accent : "transparent"
                        Behavior on color { ColorAnimation { duration: 90 } } }
                    Text { anchors.left: parent.left; anchors.leftMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           text: ctxItem.modelData.label
                           color: ctxItem.modelData.enabled === false
                                  ? Theme.muted
                                  : ctxHover.hovered ? "white" : Theme.text
                           font.family: Theme.font; font.pixelSize: 13 }
                    HoverHandler { id: ctxHover }
                    MouseArea { anchors.fill: parent
                        enabled: ctxItem.modelData.enabled !== false
                        onClicked: { var exec = win.contextExec
                                     win.closeContext()
                                     if (exec) Apps.launchExec(exec) } } } }
        }
    }
    Shortcut { sequence: "Escape"; enabled: win.contextName !== ""
               onActivated: win.closeContext() }
    // Layer-shell dock has no keyboard focus: click-away inside the
    // surface + a quiet timeout close the menu in a real session.
    MouseArea { anchors.fill: parent; z: -1
        visible: win.contextName !== ""
        onClicked: win.closeContext() }
    Timer { interval: 8000; running: win.contextName !== ""
            onTriggered: win.closeContext() }
    Component.onCompleted: {
        // QA only: screenshot the context menu enlarged.
        if (ShellPrefs.getString("qa/dock-context", "") === "1"
                && win.entries.length > 0)
            win.openContext(win.entries[0].name, "", true,
                            win.cellCentre(0) + 4)
    }
}
