pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassDisks
// Disks — Disk Utility grammar from Pratik's reference, Glass naming.
// Real lsblk + /proc/mounts data only. Destructive actions always ask
// first and are then refused by the backend (system volumes outright);
// nothing is ever formatted, partitioned or restored from here.
GlassWindow {
    id: win
    width: 1060; height: 720; visible: true; title: qsTr("Disk Utility")
    minimumWidth: 860; minimumHeight: 580
    color: "transparent"
    toolbarHeight: 78
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
    }
    property string selectedKey: ""
    property bool sidebarVisible: true
    property bool infoVisible: true
    property string pendingAction: ""
    function keyOf(v) { return v.device + "|" + v.mountPoint }
    function selected() {
        var vols = Array.from(Disks.mounts), root = null
        for (var i = 0; i < vols.length; i++) {
            if (win.keyOf(vols[i]) === win.selectedKey) return vols[i]
            if (vols[i].mountPoint === "/") root = vols[i]
        }
        return root !== null ? root : (vols.length > 0 ? vols[0] : null)
    }
    function siblingCount(v) {
        if (!v || !v.parentDevice) return 1
        var vols = Array.from(Disks.mounts), n = 0
        for (var i = 0; i < vols.length; i++)
            if (vols[i].parentDevice === v.parentDevice) n++
        return Math.max(1, n)
    }
    function sidebarRows() {
        var rows = new Array(), vols = Array.from(Disks.mounts)
        var lastGroup = "", lastParent = "\0"
        for (var i = 0; i < vols.length; i++) {
            var v = vols[i]
            if (v.group !== lastGroup) {
                lastGroup = v.group; lastParent = "\0"
                rows.push({ kind: "header", label: lastGroup })
            }
            var parent = v.parentDevice ? v.parentDevice : ""
            if (parent !== "" && parent !== lastParent) {
                lastParent = parent
                rows.push({ kind: "disk",
                            label: v.parentName ? v.parentName : parent,
                            sub: parent })
                rows.push({ kind: "volumes", label: qsTr("Volumes") })
            }
            rows.push({ kind: "volume", vol: v, indent: parent !== "" })
        }
        return rows
    }
    function confirmDestructive(action) {
        win.pendingAction = action
        confirmDialog.title = qsTr("%1 “%2”?").arg(action)
            .arg(win.selected() ? win.selected().name : "")
        confirmDialog.message = qsTr("This can erase data on the volume. Glass Disks will ask the system backend, which refuses system volumes and does not perform destructive changes.")
        confirmDialog.open()
    }

    component ToolAction: Item {
        id: ta
        property string icon: "info"
        property string label: ""
        property bool enabled: true
        property bool danger: false
        property bool selected: false
        signal clicked()
        width: 58; height: 62
        opacity: ta.enabled ? 1 : 0.38
        scale: taArea.pressed && ta.enabled ? 0.93 : 1
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Behavior on scale { NumberAnimation { duration: Theme.fadeMs
                                              easing.type: Easing.OutCubic } }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: 2
            width: 34; height: 34; radius: 17
            color: ta.selected ? Theme.selection
                 : (taArea.containsMouse && ta.enabled
                    ? Theme.capsuleHover : Theme.capsule)
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            border.color: Theme.hairline; border.width: 1
            GlassIcon { anchors.centerIn: parent; name: ta.icon
                        width: 17; height: 17
                        color: ta.danger ? Theme.danger
                             : ta.selected ? Theme.accent : Theme.text }
        }
        Text { anchors.horizontalCenter: parent.horizontalCenter; y: 40
               text: ta.label; color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead }
        MouseArea { id: taArea; anchors.fill: parent; hoverEnabled: true
                    enabled: ta.enabled; onClicked: ta.clicked() }
        Accessible.role: Accessible.Button; Accessible.name: ta.label
    }
    component Legend: Item {
        property color dot: Theme.accent
        property string label: ""
        property string value: ""
        height: 36
        Rectangle { width: 8; height: 8; radius: 4; y: 3
                    color: parent.dot }
        Text { x: 14; text: parent.label; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: Font.DemiBold }
        Text { x: 14; y: 20; text: parent.value; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
    }
    component DetailCell: Item {
        property string label: ""
        property string value: ""
        property bool last: false
        height: 34
        Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
               width: parent.width * 0.42; elide: Text.ElideRight
               text: parent.label; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
        Text { anchors.right: parent.right; anchors.rightMargin: 4
               anchors.verticalCenter: parent.verticalCenter
               width: parent.width * 0.56; elide: Text.ElideMiddle
               horizontalAlignment: Text.AlignRight
               text: parent.value; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.callout }
        Rectangle { visible: !parent.last
                    anchors.bottom: parent.bottom; anchors.left: parent.left
                    anchors.right: parent.right; anchors.rightMargin: 4
                    height: 1; color: Theme.separator }
    }

    // ---- Toolbar: View · title · Volume/First Aid/…/Info circles ----
    Item {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: win.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.top: parent.top; anchors.topMargin: 18
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        ToolAction { x: 104; anchors.top: parent.top; anchors.topMargin: 6
                     icon: "sidebar"; label: qsTr("View")
                     selected: win.sidebarVisible
                     onClicked: win.sidebarVisible = !win.sidebarVisible }
        Text { x: 172; anchors.top: parent.top; anchors.topMargin: 16
               text: qsTr("Disk Utility"); color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.title3
               font.weight: Font.DemiBold }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.top: parent.top; anchors.topMargin: 6; spacing: 2
