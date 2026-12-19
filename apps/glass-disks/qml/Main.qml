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
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    // Tabbing used to walk focus below the sidebar/detail fold
    // (eject buttons clipped, ring invisible): reveal the
    // focused item in its innermost scroller.
    onActiveFocusItemChanged: {
        var item = win.activeFocusItem
        if (!item) return
        for (var n = item.parent; n; n = n.parent) {
            if (n.contentY === undefined
                    || n.contentHeight === undefined
                    || n.contentItem === undefined) continue
            var pos = item.mapToItem(n.contentItem, 0, 0)
            if (n.contentHeight > n.height && item.height < n.height) {
                if (pos.y < n.contentY)
                    n.contentY = Math.max(0, pos.y - 8)
                else if (pos.y + item.height > n.contentY + n.height)
                    n.contentY = Math.min(n.contentHeight - n.height,
                        pos.y + item.height - n.height + 8)
            }
            if (n.contentWidth > n.width && item.width < n.width) {
                if (pos.x < n.contentX)
                    n.contentX = Math.max(0, pos.x - 8)
                else if (pos.x + item.width > n.contentX + n.width)
                    n.contentX = Math.min(n.contentWidth - n.width,
                        pos.x + item.width - n.width + 8)
            }
            return
        }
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
        confirmDialog.message = qsTr("This can erase data on the volume. Disk Utility will ask the system backend, which refuses system volumes and does not perform destructive changes.")
        confirmDialog.open()
    }

    // Keyboard selection walks the volume rows only (headers/disks
    // are structure, not selectable), wrapping like a sidebar list.
    function moveSelection(dir) {
        var vols = Array.from(Disks.mounts)
        if (vols.length === 0) return
        var cur = win.selected(), at = -1
        for (var i = 0; i < vols.length; i++)
            if (cur && win.keyOf(vols[i]) === win.keyOf(cur)) at = i
        var next = at < 0 ? 0
                 : (at + dir + vols.length) % vols.length
        win.selectedKey = win.keyOf(vols[next])
        // Reveal: arrowing past the sidebar fold used to move the
        // selection out of sight (ListView never scrolls itself).
        var rows = win.sidebarRows()
        for (var r = 0; r < rows.length; r++)
            if (rows[r].kind === "volume"
                && win.keyOf(rows[r].vol) === win.selectedKey) {
                sidebar.positionViewAtIndex(r, ListView.Contain)
                break
            }
    }
    function openVolumeMenu(vol, x, y) {
        if (!vol) return
        win.selectedKey = win.keyOf(vol)
        volumeMenu.device = vol.device
        volumeMenu.model = [
            { label: qsTr("Open in Files"), id: "reveal",
              enabled: vol.mounted,
              why: vol.mounted ? undefined : qsTr("Not mounted") },
            { label: vol.mounted ? qsTr("Unmount") : qsTr("Mount"),
              id: vol.mounted ? "unmount" : "mount",
              enabled: !Disks.busy
                       && (vol.mounted ? vol.canUnmount : true),
              why: vol.mounted && !vol.canUnmount
                   ? qsTr("System volume") : undefined },
            { label: qsTr("Eject"), id: "eject",
              enabled: !Disks.busy && vol.removable
                       && (!vol.mounted || vol.canUnmount),
              why: !vol.removable ? qsTr("Not removable") : undefined },
            { label: qsTr("First Aid"), id: "smart",
              enabled: !Disks.busy },
            { separator: true },
            { label: qsTr("Copy Mount Point"), id: "copyMount",
              enabled: vol.mounted && vol.mountPoint.length > 0,
              why: vol.mounted ? undefined : qsTr("Not mounted") },
            { label: qsTr("Copy Device"), id: "copyDevice" },
            { label: qsTr("Copy Volume UUID"), id: "copyUuid",
              enabled: vol.uuid.length > 0,
              why: vol.uuid.length > 0 ? undefined
                                       : qsTr("Not reported") },
            { label: qsTr("Copy Volume Info"), id: "copyInfo" } ]
        volumeMenu.openAt(x, y)
    }

    component ToolAction: Item {
        id: ta
        property string icon: "info"
        property string label: ""
        property bool enabled: true
        property bool danger: false
        property bool selected: false
        property bool toggle: false // View/Info only
        property string accessibleName: ""
        property string why: ""
        signal clicked()
        width: 58; height: 62
        objectName: "localFocus"
        activeFocusOnTab: ta.enabled
        Keys.onSpacePressed: if (ta.enabled) ta.clicked()
        Keys.onReturnPressed: if (ta.enabled) ta.clicked()
        Keys.onEnterPressed: if (ta.enabled) ta.clicked() // keypad
        Rectangle { anchors.fill: parent; anchors.margins: 1
                    radius: Theme.radiusCard
                    color: "transparent"
                    visible: ta.activeFocus
                    border.width: 2; border.color: Theme.accentText }
        // Disabled desaturates (Theme grammar), never blanket opacity.
        scale: taArea.pressed && ta.enabled && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: 4
            width: 34; height: 34; radius: 17
            color: !ta.enabled ? Theme.disabledCapsule
                 : taArea.pressed ? Theme.selection
                 : ta.selected ? Theme.selection
                 : (taArea.containsMouse ? Theme.capsuleHover
                                         : Theme.capsule)
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            border.color: Theme.hairline; border.width: 1
            GlassIcon { anchors.centerIn: parent; name: ta.icon
                        width: Theme.iconGlyph; height: Theme.iconGlyph
                        color: !ta.enabled ? Theme.disabledText
                             : ta.danger ? Theme.dangerText
                             : ta.selected ? Theme.accentText : Theme.text }
        }
        Text { anchors.horizontalCenter: parent.horizontalCenter; y: 42
               width: parent.width; elide: Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               text: ta.label
               color: ta.enabled ? Theme.muted : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.subhead }
        // Hover stays live while disabled so the tooltip can
        // say WHY (the reason was AT-only); click stays gated.
        MouseArea { id: taArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: if (ta.enabled) ta.clicked() }
        readonly property string _tipText: ta.enabled
            ? (ta.accessibleName.length > 0 ? ta.accessibleName : ta.label)
            : (ta.why.length > 0
               ? (ta.accessibleName.length > 0 ? ta.accessibleName
                                               : ta.label)
                 + " — " + ta.why : ta.label)
        readonly property bool _tipWanted: ta._tipText.length > 0
            && (taArea.containsMouse || ta.activeFocus)
        property bool _tipShown: false
        property real _tipX: 0
        function _placeTip() {
            var centred = (ta.width - taTip.width) / 2
            if (!win) { ta._tipX = centred; return }
            var origin = ta.mapToItem(null, 0, 0)
            var lo = 4 - origin.x
            var hi = win.width - taTip.width - 4 - origin.x
            ta._tipX = hi < lo ? lo
                       : Math.max(lo, Math.min(hi, centred))
        }
        on_TipShownChanged: if (ta._tipShown) ta._placeTip()
        on_TipWantedChanged: {
            if (ta._tipWanted) taTipTimer.restart()
            else { taTipTimer.stop(); ta._tipShown = false }
        }
        Timer { id: taTipTimer; interval: 450
                onTriggered: if (ta._tipWanted) ta._tipShown = true }
        Rectangle { id: taTip; z: 60; visible: opacity > 0.01
            opacity: ta._tipShown ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs } }
            x: ta._tipX; y: parent.height + 6
            width: Math.min(taTipText.implicitWidth + 20, 260)
            height: 24; radius: 12
            color: Theme.panelColor
            border.color: Theme.hairline; border.width: 1
            Text { id: taTipText; anchors.centerIn: parent
                   width: Math.min(implicitWidth, 240)
                   elide: Text.ElideRight
                   text: taTip.opacity > 0.01 ? ta._tipText : ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
        Accessible.role: Accessible.Button
        Accessible.name: ta.accessibleName.length > 0
                         ? ta.accessibleName : ta.label
        Accessible.checkable: ta.toggle
        Accessible.checked: ta.selected
        Accessible.description: !ta.enabled ? ta.why : ""
        Accessible.onPressAction: if (ta.enabled) ta.clicked()
    }
    component Legend: Item {
        property color dot: Theme.accent
        property string label: ""
        property string value: ""
        height: 36
        Rectangle { width: 8; height: 8; radius: 4; y: 3
                    color: parent.dot
                    border.width: 1; border.color: Theme.hairline }
        Text { x: 14; width: parent.width - 18; elide: Text.ElideRight
               text: parent.label; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: Font.DemiBold }
        Text { x: 14; y: 20; width: parent.width - 18
               elide: Text.ElideRight
               text: parent.value; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
    }
    component DetailCell: Item {
        property string label: ""
        property string value: ""
        property bool last: false
        property bool middle: false
        property bool mono: false
        height: 34
        Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
               width: parent.width * 0.42; elide: Text.ElideRight
               text: parent.label; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
        Text { anchors.right: parent.right
               anchors.verticalCenter: parent.verticalCenter
               width: parent.width * 0.56
               elide: parent.middle ? Text.ElideMiddle : Text.ElideRight
               horizontalAlignment: Text.AlignRight
               text: parent.value; color: Theme.text
               font.family: parent.mono ? Theme.monoFont : Theme.font
               font.pixelSize: Theme.callout }
        Rectangle { visible: !parent.last
                    anchors.bottom: parent.bottom; anchors.left: parent.left
                    anchors.right: parent.right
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
                     icon: "sidebar"; label: qsTr("View"); toggle: true
                     selected: win.sidebarVisible
                     onClicked: win.sidebarVisible = !win.sidebarVisible }
        Text { x: 172; anchors.top: parent.top; anchors.topMargin: 16
               width: Math.max(80, parent.width - 172 - 492)
               elide: Text.ElideRight
               text: qsTr("Disk Utility"); color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.title3
               font.weight: Font.DemiBold }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.top: parent.top; anchors.topMargin: 6; spacing: 2
            ToolAction { icon: "plus"; label: qsTr("Volume")
                accessibleName: qsTr("Add Volume")
                why: Disks.busy ? qsTr("Busy") : qsTr("No volume selected")
                enabled: !Disks.busy && win.selected() !== null
                onClicked: {
                    if (win.selected() && !win.selected().mounted)
                        Disks.mountVolume(win.selected().device)
                    else win.confirmDestructive(qsTr("Add Volume"))
                } }
            ToolAction { icon: "minus"; label: qsTr("Volume")
                accessibleName: qsTr("Delete Volume")
                why: Disks.busy ? qsTr("Busy") : qsTr("No volume selected")
                enabled: !Disks.busy && win.selected() !== null
                onClicked: win.confirmDestructive(qsTr("Delete Volume")) }
            ToolAction { icon: "first-aid"; label: qsTr("First Aid")
                why: Disks.busy ? qsTr("Busy") : qsTr("No volume selected")
                enabled: !Disks.busy && win.selected() !== null
                onClicked: Disks.checkSmart(win.selected().device) }
            ToolAction { icon: "columns"; label: qsTr("Partition")
                why: Disks.busy ? qsTr("Busy") : qsTr("No volume selected")
                enabled: !Disks.busy && win.selected() !== null
                onClicked: win.confirmDestructive(qsTr("Partition")) }
            ToolAction { icon: "trash"; label: qsTr("Erase"); danger: true
                why: Disks.busy ? qsTr("Busy") : qsTr("No volume selected")
                enabled: !Disks.busy && win.selected() !== null
                onClicked: win.confirmDestructive(qsTr("Erase")) }
            ToolAction { icon: "refresh"; label: qsTr("Restore")
                why: Disks.busy ? qsTr("Busy") : qsTr("No volume selected")
                enabled: !Disks.busy && win.selected() !== null
                onClicked: win.confirmDestructive(qsTr("Restore")) }
            ToolAction { icon: "eject"; label: qsTr("Unmount")
                why: Disks.busy ? qsTr("Busy")
                     : win.selected() === null
                       ? qsTr("No volume selected")
                       : !win.selected().mounted ? qsTr("Not mounted")
                       : qsTr("System volume")
                enabled: !Disks.busy && win.selected() !== null
                         && win.selected().mounted
                         && win.selected().canUnmount
                onClicked: Disks.unmountVolume(win.selected().device) }
            ToolAction { icon: "info"; label: qsTr("Info"); toggle: true
                selected: win.infoVisible
                onClicked: win.infoVisible = !win.infoVisible }
        }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left
                    anchors.right: parent.right; height: 1
                    color: Theme.separator }
    }

    Item { anchors.fill: parent; anchors.topMargin: win.toolbarHeight
           anchors.bottomMargin: 38
        // ---- Sidebar tree: Internal → disk → Volumes → volume ----
        GlassSidebar { id: sidebarPane
            visible: width > 1; clip: true
            Behavior on width { NumberAnimation { duration: Theme.springMs
                                                  easing.type: Easing.OutCubic } }
            anchors.left: parent.left; anchors.leftMargin: 8
            anchors.top: parent.top; anchors.topMargin: 8
            anchors.bottom: parent.bottom; anchors.bottomMargin: 8
            width: win.sidebarVisible ? Theme.sidebarWidth : 0
            ListView { id: sidebar; width: parent.width - 16
                       height: parent.height - 16
                       x: 8; y: 8; clip: true
                       model: win.sidebarRows()
                       objectName: "localFocus"
                       activeFocusOnTab: win.sidebarVisible
                       keyNavigationEnabled: false
                       Accessible.role: Accessible.List
                       Accessible.name: qsTr("Volumes")
                       Accessible.description:
                           qsTr("Arrow keys move the selection.")
                       Keys.onUpPressed: win.moveSelection(-1)
                       Keys.onDownPressed: win.moveSelection(1)
                delegate: Item { id: srow; required property var modelData
                    width: sidebar.width
                    height: srow.modelData.kind === "header" ? 30
                          : srow.modelData.kind === "volume"
                            ? Theme.sidebarRow : 28
                    Accessible.role: srow.modelData.kind === "volume"
                                     ? Accessible.NoRole
                                     : Accessible.StaticText
                    Accessible.name: srow.modelData.kind === "volume"
                                     ? "" : srow.modelData.label
                    Text { visible: srow.modelData.kind === "header"
                           x: Theme.groupHeaderLeft
                           anchors.bottom: parent.bottom
                           anchors.bottomMargin: 5
                           width: parent.width - Theme.groupHeaderLeft - 8
                           elide: Text.ElideRight
                           text: srow.modelData.kind === "header"
                                 ? srow.modelData.label : ""
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    Row { visible: srow.modelData.kind === "disk"
                          x: 14; anchors.verticalCenter: parent.verticalCenter
                          spacing: 7; width: parent.width - 20
                        GlassIcon { name: "disk"; width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
                                    color: Theme.muted
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { width: parent.width - 24; elide: Text.ElideRight
                               text: srow.modelData.kind === "disk"
                                     ? srow.modelData.label : ""
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold
                               anchors.verticalCenter: parent.verticalCenter } }
                    Row { visible: srow.modelData.kind === "volumes"
                          x: 28; anchors.verticalCenter: parent.verticalCenter
                          spacing: 7; width: parent.width - 34
                        GlassIcon { name: "collections"
                                    width: Theme.sidebarGlyph
                                    height: Theme.sidebarGlyph
                                    color: Theme.muted
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { text: srow.modelData.kind === "volumes"
                                     ? srow.modelData.label : ""
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.verticalCenter: parent.verticalCenter } }
                    Rectangle { visible: srow.modelData.kind === "volume"
                        anchors.fill: parent; anchors.topMargin: 1
                        anchors.bottomMargin: 1
                        radius: Theme.sidebarRowRadius
                        // Sidebar selection is the quiet grey pill
                        // (SidebarItem grammar), not an accent slab.
                        color: srow.modelData.kind === "volume"
                               && win.selected() !== null
                               && win.keyOf(srow.modelData.vol)
                                  === win.keyOf(win.selected())
                               ? (sideArea.containsMouse
                                  ? Theme.sidebarSelectionHover
                                  : Theme.sidebarSelection)
                               : sideArea.pressed
                                 ? Theme.sidebarSelection
                                 : (sideArea.containsMouse ? Theme.hover
                                                         : "transparent")
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        Row { x: srow.modelData.kind === "volume"
                                 && srow.modelData.indent ? 42 : 14
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 7; width: parent.width - x - 8
                            GlassIcon { name: "disk"; width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
                                anchors.verticalCenter: parent.verticalCenter
                                color: srow.modelData.kind === "volume"
                                       && win.selected() !== null
                                       && win.keyOf(srow.modelData.vol)
                                          === win.keyOf(win.selected())
                                       ? Theme.text : Theme.muted }
                            Text { elide: Text.ElideRight
                                   width: parent.width - 24
                                          - (ejectBtn.visible ? 28 : 0)
                                          - (roleText.visible
                                             ? roleText.implicitWidth + 6 : 0)
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: srow.modelData.kind === "volume"
                                         ? srow.modelData.vol.name : ""
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: srow.modelData.kind
                                                === "volume"
                                       && win.selected() !== null
                                       && win.keyOf(srow.modelData.vol)
                                          === win.keyOf(win.selected())
                                       ? Font.DemiBold : Font.Normal }
                            Text { id: roleText
                                   visible: srow.modelData.kind === "volume"
                                            && !!srow.modelData.vol.role
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: Math.min(implicitWidth, 90)
                                   elide: Text.ElideRight
                                   text: visible ? srow.modelData.vol.role : ""
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        GlassIcon { id: ejectBtn; z: 1 // above sideArea
                            // Opacity, not visible: a hover-only
                            // visible:false button can never take
                            // keyboard focus. Eligible rows reserve
                            // the slot (name width above), so the
                            // label no longer shifts on hover.
                            visible: srow.modelData.kind === "volume"
                                     && srow.modelData.vol.removable
                                     && srow.modelData.vol.mounted
                                     && srow.modelData.vol.canUnmount
                            opacity: sideArea.containsMouse
                                     || ejectArea.containsMouse
                                     || ejectBtn.activeFocus ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.fadeMs } }
                            objectName: "localFocus"
                            activeFocusOnTab: visible
                            Keys.onSpacePressed: Disks.ejectVolume(
                                srow.modelData.vol.device)
                            Keys.onReturnPressed: Disks.ejectVolume(
                                srow.modelData.vol.device)
                            Keys.onEnterPressed: Disks.ejectVolume(
                                srow.modelData.vol.device) // keypad
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            name: "eject"; width: 14; height: 14
                            color: ejectArea.containsMouse
                                   || ejectBtn.activeFocus
                                   ? Theme.text : Theme.muted
                            Rectangle { anchors.fill: parent
                                        anchors.margins: -3; radius: 7
                                        color: "transparent"
                                        visible: ejectBtn.activeFocus
                                        border.width: 2
                                        border.color: Theme.accentText }
                            MouseArea { id: ejectArea
                                        anchors.fill: parent
                                        anchors.margins: -7
                                        hoverEnabled: true
                                        enabled: ejectBtn.opacity > 0.01
                                        onClicked:
                                            Disks.ejectVolume(
                                                srow.modelData.vol.device) }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Eject %1").arg(
                                srow.modelData.kind === "volume"
                                ? srow.modelData.vol.name : "")
                            Accessible.onPressAction:
                                if (srow.modelData.kind === "volume")
                                    Disks.ejectVolume(
                                        srow.modelData.vol.device) }
                        MouseArea { id: sideArea; anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: srow.modelData.kind === "volume"
                                    acceptedButtons: Qt.LeftButton
                                                     | Qt.RightButton
                                    onClicked: function(mouse) {
                                        if (mouse.button === Qt.RightButton) {
                                            var pt = sideArea.mapToItem(
                                                null, mouse.x, mouse.y)
                                            win.openVolumeMenu(
                                                srow.modelData.vol,
                                                pt.x, pt.y)
                                        } else win.selectedKey
                                            = win.keyOf(srow.modelData.vol)
                                    } }
                        Accessible.role: srow.modelData.kind === "volume"
                                         ? Accessible.ListItem
                                         : Accessible.NoRole
                        Accessible.name: srow.modelData.kind === "volume"
                            ? srow.modelData.vol.name + ", "
                              + (srow.modelData.vol.mounted
                                 ? srow.modelData.vol.mountPoint
                                 : qsTr("not mounted"))
                            : ""
                        Accessible.selected: srow.modelData.kind === "volume"
                            && win.selected() !== null
                            && win.keyOf(srow.modelData.vol)
                               === win.keyOf(win.selected())
                        Accessible.onPressAction:
                            if (srow.modelData.kind === "volume")
                                win.selectedKey
                                    = win.keyOf(srow.modelData.vol) } } }
        }

        Rectangle { anchors.fill: sidebarPane; anchors.margins: 2
                    radius: Theme.radiusCard; color: "transparent"
                    border.width: 2; border.color: Theme.accentText
                    visible: sidebar.activeFocus && win.sidebarVisible
                    z: 3 }
        // ---- Detail ----
        Flickable { id: detailFlick
                    x: sidebarPane.x + sidebarPane.width + 12
                    width: parent.width - x - 20
                    anchors.top: parent.top; anchors.bottom: parent.bottom
                    clip: true; contentHeight: detailCol.implicitHeight + 48
                    objectName: "localFocus"
                    activeFocusOnTab: contentHeight > height
                    Accessible.role: Accessible.Grouping
                    Accessible.name: qsTr("Volume details")
                    Accessible.description:
                        qsTr("Arrow keys scroll the details.")
                    function scrollBy(dy) {
                        detailFlick.contentY = Math.max(0, Math.min(
                            detailFlick.contentHeight - detailFlick.height,
                            detailFlick.contentY + dy)) }
                    Keys.onUpPressed: detailFlick.scrollBy(-48)
                    Keys.onDownPressed: detailFlick.scrollBy(48)
                    Keys.onPressed: function(event) {
                        if (event.key === Qt.Key_PageUp) {
                            detailFlick.scrollBy(-detailFlick.height)
                            event.accepted = true }
                        else if (event.key === Qt.Key_PageDown) {
                            detailFlick.scrollBy(detailFlick.height)
                            event.accepted = true }
                        else if (event.key === Qt.Key_Home) {
                            detailFlick.contentY = 0
                            event.accepted = true }
                        else if (event.key === Qt.Key_End) {
                            detailFlick.scrollBy(1000000)
                            event.accepted = true } }
            Column { id: detailCol; y: 22; width: parent.width; spacing: 20
                // Gentle crossfade when the selection changes.
                NumberAnimation { id: detailFade; target: detailCol
                    property: "opacity"; to: 1; duration: Theme.fadeMs
                    easing.type: Easing.OutCubic }
                Connections { target: win
                    function onSelectedKeyChanged() {
                        detailFlick.contentY = 0
                        if (!Theme.reduceMotion) {
                            detailCol.opacity = 0.35
                            detailFade.restart()
                        } } }
                Text { visible: Disks.error.length > 0
                       width: parent.width; wrapMode: Text.Wrap
                       color: Theme.dangerText; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; text: Disks.error }
                EmptyState { visible: win.selected() === null
                             topPadding: 72
                             anchors.horizontalCenter: parent.horizontalCenter
                             icon: "disk"; title: qsTr("No volumes")
                             detail: qsTr("No storage volumes were found on this machine.") }
                Column { visible: win.selected() !== null
                         width: parent.width; spacing: 20
                    // Header: drive icon, bold name, subtitle, capacity box
                    Item { width: parent.width; height: 76
                        Rectangle { id: driveIcon; width: 58; height: 58
                                    radius: Theme.radiusMedia
                                    color: Theme.grouped
                                    border.color: Theme.hairline
                                    border.width: 1
                            Rectangle { x: 10; y: 12; width: 38; height: 26
                                        radius: 5; color: Theme.capsule
                                        border.color: Theme.hairline
                                        border.width: 1
                                Rectangle { x: 6; y: 6; width: 26; height: 3
                                            radius: 1.5; color: Theme.muted }
                                Rectangle { x: 6; y: 13; width: 18; height: 3
                                            radius: 1.5; color: Theme.off } }
                            Rectangle { x: 34; y: 34; width: 18; height: 18
                                        radius: 9; color: Theme.accent
                                GlassIcon { anchors.centerIn: parent
                                            name: "disk"; width: 11
                                            height: 11; color: Theme.accentInk } } }
                        Column { anchors.left: driveIcon.right
                                 anchors.leftMargin: 16
                                 anchors.right: capBox.left
                                 anchors.rightMargin: 16
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 3
                            Text { width: parent.width; elide: Text.ElideRight
                                   text: win.selected() ? win.selected().name : ""
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title1; font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   text: win.selected()
                                       ? win.selected().fsType.toUpperCase()
                                         + (win.selected().role
                                            ? " " + win.selected().role : "")
                                         + qsTr(" volume")
                                         + (win.selected().model
                                            ? " · " + win.selected().model : "")
                                         + (win.selected().readOnly
                                            ? qsTr(" · read-only") : "")
                                       : "" }
                            Text { width: parent.width; elide: Text.ElideMiddle
                                   color: Theme.muted; font.family: Theme.monoFont
                                   font.pixelSize: Theme.subhead
                                   text: win.selected() ? win.selected().device : "" } }
                        Column { id: capBox; anchors.right: parent.right
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 4
                            Rectangle { width: 118; height: 38
                                        radius: Theme.radiusRow
                                        color: Theme.grouped
                                        border.color: Theme.hairline
                                        border.width: 1
                                Text { anchors.centerIn: parent
                                       width: parent.width - 12
                                       elide: Text.ElideRight
                                       horizontalAlignment: Text.AlignHCenter
                                       text: win.selected()
                                             ? win.selected().totalText : ""
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold } }
                            Text { width: 118; horizontalAlignment: Text.AlignHCenter
                                   elide: Text.ElideRight
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   font.letterSpacing: 0.8
                                   text: win.siblingCount(win.selected()) === 1
                                         ? qsTr("1 VOLUME")
                                         : qsTr("%1 VOLUMES")
                                               .arg(win.siblingCount(win.selected())) } } }
                    // Usage bar + legend
                    Column { width: parent.width; spacing: 10
                        Rectangle { width: parent.width; height: 18
                                    radius: height / 2
                                    color: Theme.off; clip: true
                                    border.color: Theme.hairline; border.width: 1
                                    Accessible.role: Accessible.ProgressBar
                                    Accessible.name: win.selected()
                                        ? qsTr("Used %1, other volumes %2, free %3")
                                              .arg(win.selected().usedText)
                                              .arg(win.selected().otherText)
                                              .arg(win.selected().availText)
                                        : qsTr("Volume usage")
                            Rectangle { height: parent.height; color: Theme.accent
                                width: win.selected()
                                       && win.selected().usedFraction > 0
                                       ? Math.max(3, parent.width
                                           * Math.min(1, win.selected().usedFraction))
                                       : 0
                                Behavior on width { NumberAnimation {
                                    duration: Theme.springMs
                                    easing.type: Easing.OutCubic } } }
                            Rectangle { height: parent.height
                                color: Theme.dark ? "#5a5a62" : "#a9a9b2"
                                x: parent.width * (win.selected()
                                   ? Math.min(1, win.selected().usedFraction) : 0)
                                width: win.selected()
                                       && win.selected().otherFraction > 0
                                       ? Math.max(0, Math.min(parent.width - x,
                                           Math.max(3, parent.width
                                           * Math.min(1, win.selected().otherFraction))))
                                       : 0
                                Behavior on x { NumberAnimation {
                                    duration: Theme.springMs
                                    easing.type: Easing.OutCubic } }
                                Behavior on width { NumberAnimation {
                                    duration: Theme.springMs
                                    easing.type: Easing.OutCubic } } } }
                        Row { width: parent.width
                            Legend { width: parent.width / 3; dot: Theme.accent
                                     label: qsTr("Used")
                                     value: win.selected()
                                            ? win.selected().usedText : "" }
                            Legend { width: parent.width / 3
                                     dot: Theme.dark ? "#5a5a62" : "#a9a9b2"
                                     label: qsTr("Other Volumes")
                                     value: win.selected()
                                            ? win.selected().otherText : "" }
                            Legend { width: parent.width / 3
                                     dot: Theme.off; label: qsTr("Free")
                                     value: win.selected()
                                            ? win.selected().availText : "" } }
                        Text { visible: win.selected() !== null
                                        && !win.selected().mounted
                               width: parent.width; wrapMode: Text.Wrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               text: qsTr("Not mounted — used and free space are unknown until it is mounted. Use Volume + to mount it.") } }
                    // Details grid
                    Column { visible: height > 1; clip: true
                             opacity: win.infoVisible ? 1 : 0
                             height: win.infoVisible ? implicitHeight : 0
                             Behavior on height { NumberAnimation {
                                 duration: Theme.springMs
                                 easing.type: Easing.OutCubic } }
                             Behavior on opacity { NumberAnimation {
                                 duration: Theme.fadeMs } }
                             width: parent.width; spacing: 0
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                middle: true; mono: true
                                label: qsTr("Mount Point")
                                value: win.selected()
                                    ? (win.selected().mounted
                                       ? win.selected().mountPoint
                                         + (win.selected().readOnly
                                            ? qsTr(" (Read-Only)") : "")
                                       : qsTr("Not mounted")) : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                label: qsTr("Type")
                                value: win.selected()
                                    ? win.selected().fsType.toUpperCase()
                                      + (win.selected().role
                                         ? " " + win.selected().role : "")
                                    : "" } }
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                label: qsTr("Capacity")
                                value: win.selected() ? win.selected().totalText : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                label: qsTr("Owners")
                                value: win.selected()
                                    ? (win.selected().canUnmount
                                       ? qsTr("Current user")
                                       : qsTr("System")) : "" } }
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                label: qsTr("Available")
                                value: win.selected() ? win.selected().availText : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                label: qsTr("Connection")
                                value: win.selected()
                                    ? (win.selected().transport
                                       ? win.selected().transport.toUpperCase()
                                       : (win.selected().removable
                                          ? qsTr("External")
                                          : qsTr("Internal"))) : "" } }
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                last: !(win.selected() !== null
                                        && win.selected().uuid.length > 0)
                                label: qsTr("Used")
                                value: win.selected() ? win.selected().usedText : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                middle: true; mono: true
                                last: !(win.selected() !== null
                                        && win.selected().uuid.length > 0)
                                label: qsTr("Device")
                                value: win.selected() ? win.selected().device : "" } }
                        Row { width: parent.width; spacing: 24
                            visible: win.selected() !== null
                                     && win.selected().uuid.length > 0
                            DetailCell { width: (parent.width - 24) / 2
                                middle: true; last: true; mono: true
                                label: qsTr("Volume UUID")
                                value: win.selected() ? win.selected().uuid : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                last: true
                                label: qsTr("Health")
                                value: win.selected() !== null
                                       && Disks.smartDevice
                                          === win.selected().device
                                       ? Disks.smartStatus
                                       : qsTr("Not checked — First Aid") } } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           visible: win.selected() !== null
                                    && win.selected().mounted
                                    && !win.selected().canUnmount
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           text: win.selected() ? win.selected().unmountReason : "" }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           visible: Disks.smartDevice.length > 0
                                    && win.selected() !== null
                                    && Disks.smartDevice === win.selected().device
                                    && Disks.smartDetail.length > 0
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: Disks.smartDetail } } } }
        Rectangle { anchors.fill: detailFlick; anchors.margins: 2
                    radius: Theme.radiusCard; color: "transparent"
                    border.width: 2; border.color: Theme.accentText
                    visible: detailFlick.activeFocus; z: 3 }
    }

    Item { anchors.left: parent.left; anchors.right: parent.right
           anchors.bottom: parent.bottom; height: 38
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.leftMargin: 20; anchors.right: parent.right
                    anchors.rightMargin: 20; height: 1; color: Theme.separator }
        Text { anchors.left: parent.left; anchors.leftMargin: 20
               anchors.right: statusAction.visible ? statusAction.left
                                                    : parent.right
               anchors.rightMargin: statusAction.visible ? 12 : 20
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               text: Disks.status.length > 0 ? Disks.status
                     : qsTr("%1 volume(s) · system volumes are never modified here")
                           .arg(Disks.mounts.length)
               color: Disks.isError ? Theme.dangerText : Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
        // Cancel a running job, or a quiet refreshing note while
        // lsblk merges in — the list itself never blocks on either.
        Text { id: statusAction
               anchors.right: parent.right; anchors.rightMargin: 20
               anchors.verticalCenter: parent.verticalCenter
               visible: Disks.busy || Disks.refreshing
               text: Disks.busy ? qsTr("Cancel") : qsTr("Refreshing…")
               color: !Disks.busy ? Theme.muted
                    : statusArea.pressed
                      ? Qt.darker(Theme.accentText, 1.25) : Theme.accentText
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: Disks.busy ? Font.DemiBold : Font.Normal
               font.underline: (statusArea.containsMouse
                                || statusAction.activeFocus) && Disks.busy
               objectName: "localFocus"
               activeFocusOnTab: Disks.busy
               Keys.onSpacePressed: Disks.cancelAction()
               Keys.onReturnPressed: Disks.cancelAction()
               Keys.onEnterPressed: Disks.cancelAction() // keypad
               MouseArea { id: statusArea; anchors.fill: parent
                           anchors.margins: -6
                           enabled: Disks.busy; hoverEnabled: true
                           cursorShape: Qt.PointingHandCursor
                           onClicked: Disks.cancelAction() }
               Accessible.role: Accessible.Button
               Accessible.name: qsTr("Cancel")
               Accessible.onPressAction:
                   if (Disks.busy) Disks.cancelAction() } }

    // Bare-focus arrows only: a focused toolbar/sidebar/eject
    // control owns Up/Down (the sidebar handles them itself, so
    // the global shortcut would double-move the selection).
    Shortcut { sequence: "Down"
               enabled: !volumeMenu.shown
                        && !(win.activeFocusItem
                             && win.activeFocusItem.objectName
                                === "localFocus")
               onActivated: win.moveSelection(1) }
    Shortcut { sequence: "Up"
               enabled: !volumeMenu.shown
                        && !(win.activeFocusItem
                             && win.activeFocusItem.objectName
                                === "localFocus")
               onActivated: win.moveSelection(-1) }
    Shortcut { sequence: "Ctrl+R"; onActivated: Disks.refresh() }
    Shortcut { sequence: "Ctrl+I"
               onActivated: win.infoVisible = !win.infoVisible }
    Shortcut { sequences: ["Return", "Enter"] // main + keypad
               enabled: !volumeMenu.shown
                        && !(win.activeFocusItem
                             && win.activeFocusItem.objectName === "localFocus")
                        && win.selected() !== null
                        && win.selected().mounted
               onActivated: Disks.revealVolume(win.selected().device) }
    GlassContextMenu { id: volumeMenu
        property string device: ""
        onTriggered: (index, id) => {
            var vol = null, vols = Array.from(Disks.mounts)
            for (var i = 0; i < vols.length; i++)
                if (vols[i].device === volumeMenu.device) vol = vols[i]
            if (!vol) return
            if (id === "reveal") Disks.revealVolume(vol.device)
            else if (id === "mount") Disks.mountVolume(vol.device)
            else if (id === "unmount") Disks.unmountVolume(vol.device)
            else if (id === "eject") Disks.ejectVolume(vol.device)
            else if (id === "smart") Disks.checkSmart(vol.device)
            else if (id === "copyMount")
                Disks.copyText(vol.mountPoint, qsTr("mount point"))
            else if (id === "copyDevice")
                Disks.copyText(vol.device, qsTr("device"))
            else if (id === "copyUuid")
                Disks.copyText(vol.uuid, qsTr("volume UUID"))
            else if (id === "copyInfo")
                Disks.copyText(Disks.volumeInfoText(vol.device),
                               qsTr("volume info")) } }
    GlassDialog { id: confirmDialog; destructive: true; glyph: "!"
                  confirmLabel: win.pendingAction.length > 0
                                ? win.pendingAction : qsTr("Continue")
                  onConfirmed: {
                      if (win.selected())
                          Disks.destructiveAction(win.pendingAction,
                                                  win.selected().device)
                  } }
}
