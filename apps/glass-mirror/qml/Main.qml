import QtQuick
import QtQuick.Window
import QtQuick.Dialogs
import GlassUI
import GlassMirror

// Mirroring (Pratik Dec 23, 2026): KDE Connect redesigned as
// the Vision phone-mirroring app, macOS iPhone-Mirroring
// grammar — flush frosted sidebar with the device list, pure
// content surface with the phone hero and grouped controls.
// Every state is real: paired / nearby / reachable / battery
// come from the daemon; no device, no daemon and no mirror
// tool each say exactly that. Nothing is faked connected.
GlassWindow {
    id: win
    sidebarPaneWidth: 248
    width: 900; height: 620
    minimumWidth: 760; minimumHeight: 520
    visible: true
    title: qsTr("Mirroring")
    color: "transparent"
    appId: "org.glassos.Mirror"; appName: qsTr("Mirroring")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh Devices"), action: "app:refresh" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Device"), items: [
            { label: qsTr("Ring Phone"), action: "app:ring" },
            { label: qsTr("Ping Phone"), action: "app:ping" },
            { label: qsTr("Send File…"), action: "app:send-file" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Mirroring"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") Mirror.refresh()
        else if (actionId === "ring" && win.device)
            Mirror.ring(win.device.id)
        else if (actionId === "ping" && win.device)
            Mirror.ping(win.device.id)
        else if (actionId === "send-file" && win.device)
            fileDialog.open()
    }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string selectedId: ""
    readonly property var device: {
        for (var i = 0; i < Mirror.devices.length; ++i)
            if (Mirror.devices[i].id === win.selectedId)
                return Mirror.devices[i]
        return Mirror.devices.length > 0 ? Mirror.devices[0]
                                         : null
    }
    readonly property var pairedDevices:
        Mirror.devices.filter(d => d.paired)
    readonly property var nearbyDevices:
        Mirror.devices.filter(d => !d.paired)

    function statusText(d) {
        if (!d) return ""
        if (d.paired && d.reachable) return qsTr("Connected")
        if (d.paired) return qsTr("Paired · Not reachable")
        return qsTr("Nearby · Not paired")
    }
    function batteryText(d) {
        if (!d || d.battery < 0) return ""
        return d.charging ? qsTr("%1% · Charging").arg(d.battery)
                          : qsTr("%1%").arg(d.battery)
    }

    // ---- Sidebar: device list on flush frosted glass ----
    GlassSidebar { id: sidebar
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left; width: 248
        TrafficLights { anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.top: parent.top
                        anchors.topMargin: 14; z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Text { anchors.top: parent.top; anchors.topMargin: 44
               anchors.left: parent.left; anchors.leftMargin: 16
               text: qsTr("Mirroring"); color: Theme.text
               font.family: Theme.font
               font.pixelSize: Theme.title2
               font.weight: Font.Bold }
        Flickable { id: sideFlick
            anchors.top: parent.top; anchors.topMargin: 78
            anchors.bottom: sideFooter.top
            anchors.left: parent.left; anchors.right: parent.right
            clip: true
            contentHeight: sideCol.implicitHeight + 16
            boundsBehavior: Flickable.StopAtBounds
            Column { id: sideCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.sidebarPad
                anchors.rightMargin: Theme.sidebarPad
                spacing: 1
                Text { visible: win.pairedDevices.length > 0
                       text: qsTr("MY PHONE")
                       color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.caption
                       font.weight: Font.Bold
                       leftPadding: 8; topPadding: 6
                       bottomPadding: 4 }
                Repeater { model: win.pairedDevices
                    delegate: DeviceRow {
                        required property var modelData
                        device: modelData } }
                Text { visible: win.nearbyDevices.length > 0
                       text: qsTr("NEARBY")
                       color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.caption
                       font.weight: Font.Bold
                       leftPadding: 8; topPadding: 14
                       bottomPadding: 4 }
                Repeater { model: win.nearbyDevices
                    delegate: DeviceRow {
                        required property var modelData
                        device: modelData } }
                Text { visible: Mirror.devices.length === 0
                                && !Mirror.scanning
                       width: parent.width - 16; x: 8
                       wrapMode: Text.Wrap
                       text: Mirror.daemonAvailable
                           ? qsTr("No phone found yet. Open KDE "
                                  + "Connect on your phone, "
                                  + "on the same Wi-Fi.")
                           : qsTr("KDE Connect is not running "
                                  + "on this computer.")
                       color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.callout
                       topPadding: 10 }
                Text { visible: Mirror.scanning
                       text: qsTr("Looking for your phone…")
                       color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.callout
                       leftPadding: 8; topPadding: 10 }
            }
        }
        Item { id: sideFooter
            anchors.bottom: parent.bottom
            anchors.left: parent.left; anchors.right: parent.right
            height: 52
            Rectangle { anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 1; color: Theme.separator }
            GlassIcon { name: "monitor"; size: 16
                        anchors.left: parent.left
                        anchors.leftMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.muted }
            Text { anchors.left: parent.left
                   anchors.leftMargin: 40
                   anchors.right: refreshBtn.left
                   anchors.verticalCenter: parent.verticalCenter
                   elide: Text.ElideRight
                   text: Mirror.thisDeviceName
                   color: Theme.muted
                   font.family: Theme.font
                   font.pixelSize: Theme.callout }
            GlassIconButton { id: refreshBtn; icon: "refresh"
                label: Mirror.scanning ? qsTr("Looking…")
                                       : qsTr("Refresh devices")
                selected: Mirror.scanning
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                onClicked: Mirror.refresh() }
        }
    }

    component DeviceRow: Rectangle {
        id: row
        property var device: null
        readonly property bool isDeviceRow: true
        // A transient model reset can hand a delegate a null or
        // nameless device: such a row is inert, never tabbable,
        // fireable or spoken (batch344 F3).
        readonly property bool _valid: row.device !== null
            && row.device !== undefined
            && String(row.device.name || "").trim().length > 0
            && String(row.device.id || "").length > 0
        // Selection is the user's choice only: win.device falls
        // back to devices[0] for the content pane, but no row
        // paints selected before one is chosen (batch344 F5).
        readonly property bool selected: row._valid
            && win.selectedId === row.device.id
        readonly property bool _unreachable: row._valid
            && !row.device.reachable
        // Ancestor visible/enabled walk (batch344 F4): hiding
        // the sidebar or disabling an ancestor gates focus,
        // activation, ink and AT, and releases held focus.
        property bool _live: true
        property bool _ready: false
        readonly property bool _usable: row._valid && row._live
        property bool _tabFlag: true
        property bool _keyHeld: false
        property int _heldKey: 0
        property string _typeBuf: ""
        width: parent ? parent.width : 232; height: 44
        implicitWidth: 180
        radius: Theme.sidebarRowRadius
        readonly property bool _hot: rowArea.containsMouse
                                     || row._keyHeld
        color: !row._usable
             ? (row.selected ? Theme.disabledCapsule
                             : "transparent")
             : row.selected
             ? (row._hot ? Theme.sidebarSelectionHover
                         : Theme.sidebarSelection)
             : (row._keyHeld
                || (rowArea.pressed && rowArea.containsMouse))
             ? Theme.sidebarSelection
             : rowArea.containsMouse ? Theme.hover
                                     : "transparent"
        Behavior on color {
            ColorAnimation { duration: Theme.hoverMs } }
        // Focus ring only for keyboard navigation; no constant
        // hairline on unfocused rows (batch344 F1).
        border.color: row.activeFocus && row._usable
                      && Theme.keyboardNavigation
                      ? Theme.focusRing : "transparent"
        border.width: row.activeFocus && row._usable
                      && Theme.keyboardNavigation
                      ? Theme.focusRingWidth : 0
        activeFocusOnTab: row._tabFlag
        function _computeLive() {
            var it = row
            while (it) {
                if (!it.visible || !it.enabled) return false
                it = it.parent
            }
            return true
        }
        function _refreshLive() { row._live = row._computeLive() }
        property var _liveWatched: []
        function _rewireLive() {
            for (var n = 0; n < row._liveWatched.length; n++) {
                row._liveWatched[n].visibleChanged
                    .disconnect(row._refreshLive)
                row._liveWatched[n].enabledChanged
                    .disconnect(row._refreshLive)
            }
            row._liveWatched = []
            var it = row
            while (it) {
                it.visibleChanged.connect(row._refreshLive)
                it.enabledChanged.connect(row._refreshLive)
                row._liveWatched.push(it)
                it = it.parent
            }
            row._refreshLive()
        }
        function _syncTab() {
            if (!row._usable) {
                row._keyHeld = false; row._heldKey = 0
                if (row.activeFocus) row.focus = false
            }
            row._tabFlag = row._usable
        }
        on_UsableChanged: if (row._ready) row._syncTab()
        onParentChanged: if (row._ready) row._rewireLive()
        Component.onCompleted: {
            row._rewireLive(); row._ready = true; row._syncTab()
        }
        Component.onDestruction: {
            for (var n = 0; n < row._liveWatched.length; n++) {
                row._liveWatched[n].visibleChanged
                    .disconnect(row._refreshLive)
                row._liveWatched[n].enabledChanged
                    .disconnect(row._refreshLive)
            }
        }
        onActiveFocusChanged: {
            if (row.activeFocus) Theme.noteFocusArrival()
            else { row._keyHeld = false; row._heldKey = 0 }
        }
        function select() {
            if (row._usable) win.selectedId = row.device.id
        }
        // Roving focus (mac sidebar grammar, batch344 F1):
        // Up/Down/Home/End move focus + selection over usable
        // sibling rows (both Repeaters share the Column, so
        // section headers are skipped by the marker), clamped.
        function _rows() {
            var out = []
            if (!row.parent) return out
            var kids = row.parent.children
            for (var i = 0; i < kids.length; ++i)
                if (kids[i].isDeviceRow && kids[i]._valid
                        && kids[i]._computeLive())
                    out.push(kids[i])
            return out
        }
        function _go(target) {
            if (target && target !== row) {
                target.forceActiveFocus(); target.select()
            }
        }
        function _move(dir) {
            var rows = row._rows(), idx = rows.indexOf(row)
            if (idx < 0 || rows.length === 0) return
            if (dir === 0) row._go(rows[0])
            else if (dir === 2) row._go(rows[rows.length - 1])
            else if (dir < 0 && idx > 0) row._go(rows[idx - 1])
            else if (dir > 0 && idx < rows.length - 1)
                row._go(rows[idx + 1])
        }
        Timer { id: typeTimer; interval: 800
                onTriggered: row._typeBuf = "" }
        function _typeAhead(ch) {
            row._typeBuf += ch.toLowerCase()
            typeTimer.restart()
            var rows = row._rows(), idx = rows.indexOf(row)
            for (var n = 1; n <= rows.length; ++n) {
                var c = rows[(idx + n) % rows.length]
                if (String(c.device.name).toLowerCase()
                        .indexOf(row._typeBuf) === 0) {
                    row._go(c); return
                }
            }
        }
        // Space/Return/Enter arm on press, fire once on
        // release; auto-repeat never, Esc cancels (F1).
        Keys.onPressed: event => {
            Theme.noteKeyboard()
            if (!row._usable) return
            if (event.key === Qt.Key_Up) row._move(-1)
            else if (event.key === Qt.Key_Down) row._move(1)
            else if (event.key === Qt.Key_Home) row._move(0)
            else if (event.key === Qt.Key_End) row._move(2)
            else if (event.key === Qt.Key_Escape && row._keyHeld) {
                row._keyHeld = false; row._heldKey = 0
            } else if (event.key === Qt.Key_Space
                    || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                if (!event.isAutoRepeat && !row._keyHeld) {
                    row._keyHeld = true; row._heldKey = event.key
                }
            } else if (event.text.length === 1
                    && event.text.charCodeAt(0) > 32
                    && !(event.modifiers
                         & (Qt.ControlModifier | Qt.AltModifier
                            | Qt.MetaModifier))) {
                row._typeAhead(event.text)
            } else return
            event.accepted = true
        }
        Keys.onReleased: event => {
            if (row._keyHeld && event.key === row._heldKey) {
                row._keyHeld = false; row._heldKey = 0
                event.accepted = true
                if (!event.isAutoRepeat) row.select()
            }
        }
        Accessible.role: Accessible.Button
        Accessible.name: row._valid
            ? row.device.name + ", " + win.statusText(row.device)
              + (win.batteryText(row.device)
                 ? ", " + win.batteryText(row.device) : "")
            : ""
        Accessible.selected: row.selected
        Accessible.focusable: row._usable
        Accessible.onPressAction: row.select()
        Rectangle { // phone chip (collapses on narrow rows, F3)
            visible: row.width >= 150
            anchors.left: parent.left; anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 30; height: 30; radius: 8
            color: row.device && row.device.reachable
                   && row._usable
                   ? Theme.accent : Theme.disabledFill
            GlassIcon { anchors.centerIn: parent
                        name: "devices"; size: 16
                        color: row.device
                               && row.device.reachable
                               && row._usable
                               ? "white" : Theme.muted } }
        Column { anchors.left: parent.left
                 anchors.leftMargin: row.width >= 150 ? 46 : 8
                 anchors.right: parent.right
                 anchors.rightMargin: 8
                 anchors.verticalCenter: parent.verticalCenter
                 spacing: 1
            Text { id: nameText
                   width: parent.width; elide: Text.ElideRight
                   text: row.device ? row.device.name : ""
                   color: !row._usable
                          || (row.selected && row._unreachable)
                          ? Theme.disabledText : Theme.text
                   font.family: Theme.font
                   font.pixelSize: Theme.fontSize
                   font.weight: Font.DemiBold }
            Text { width: parent.width; elide: Text.ElideRight
                   text: win.statusText(row.device)
                       + (win.batteryText(row.device)
                          ? " · " + win.batteryText(row.device)
                          : "")
                   color: !row._usable ? Theme.disabledText
                                       : Theme.muted
                   font.family: Theme.font
                   font.pixelSize: Theme.caption } }
        MouseArea { id: rowArea; anchors.fill: parent
                    enabled: row._usable
                    hoverEnabled: row._usable
                    cursorShape: row._usable
                                 ? Qt.PointingHandCursor
                                 : Qt.ArrowCursor
                    onClicked: {
                        Theme.noteMouseFocus()
                        row.forceActiveFocus()
                        row.select() } }
        // Truncated names name themselves on hover (F3).
        GlassTooltip { text: row._valid ? row.device.name : ""
                       shown: rowArea.containsMouse
                              && nameText.truncated }
    }
    // ---- Content: pure surface, phone hero + controls ----
    Item { id: content
        x: sidebar.width; y: 0
        width: parent.width - x; height: parent.height
        Flickable { id: contentFlick
            anchors.fill: parent
            anchors.bottomMargin: banner.visible ? 52 : 0
            clip: true
            contentHeight: contentCol.implicitHeight + 48
            boundsBehavior: Flickable.StopAtBounds
            Column { id: contentCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.pageMargin
                anchors.rightMargin: Theme.pageMargin
                y: 24; spacing: 16

                // Hero / empty state
                Column { width: parent.width; spacing: 10
                    // Phone outline, mirroring-app grammar.
                    Rectangle { anchors.horizontalCenter:
                                    parent.horizontalCenter
                        width: 92; height: 184; radius: 22
                        color: Theme.grouped
                        border.color: Theme.hairline
                        border.width: 1
                        Rectangle { anchors.top: parent.top
                            anchors.topMargin: 8
                            anchors.horizontalCenter:
                                parent.horizontalCenter
                            width: 34; height: 5; radius: 3
                            color: Theme.hairline }
                        GlassIcon { anchors.centerIn: parent
                            name: "mirror"; size: 40
                            color: win.device
                                   && win.device.reachable
                                   ? Theme.accentText
                                   : Theme.muted }
                        Text { anchors.bottom: parent.bottom
                               anchors.bottomMargin: 14
                               anchors.horizontalCenter:
                                   parent.horizontalCenter
                               visible: win.device
                                   && win.device.battery >= 0
                               text: win.batteryText(win.device)
                               color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.caption } }
                    Text { anchors.horizontalCenter:
                               parent.horizontalCenter
                           text: win.device ? win.device.name
                               : qsTr("Bring your phone close")
                           color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.title1
                           font.weight: Font.Bold }
                    Text { anchors.horizontalCenter:
                               parent.horizontalCenter
                           width: Math.min(parent.width, 440)
                           horizontalAlignment:
                               Text.AlignHCenter
                           wrapMode: Text.Wrap
                           text: win.device
                               ? win.statusText(win.device)
                                   + (win.device.paired
                                      && !win.device.reachable
                                      ? qsTr(" — open KDE "
                                          + "Connect on the "
                                          + "phone, on the "
                                          + "same Wi-Fi.")
                                      : "")
                               : Mirror.daemonAvailable
                                 ? qsTr("Install KDE Connect "
                                     + "on your phone, join "
                                     + "the same Wi-Fi, and it "
                                     + "will appear here to "
                                     + "pair.")
                                 : qsTr("KDE Connect is not "
                                     + "running on this "
                                     + "computer, so no phone "
                                     + "can connect yet.")
                           color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Row { anchors.horizontalCenter:
                              parent.horizontalCenter
                          spacing: 10
                          visible: win.device !== null
                        GlassButton {
                            visible: win.device
                                     && !win.device.paired
                            label: qsTr("Pair")
                            primary: true
                            onClicked: Mirror.pair(win.device.id) }
                        GlassButton {
                            visible: win.device
                                     && win.device.paired
                                     && win.device.reachable
                            label: qsTr("Ring Phone")
                            onClicked: Mirror.ring(win.device.id) }
                        GlassButton {
                            visible: win.device
                                     && win.device.paired
                            label: qsTr("Unpair")
                            danger: true
                            onClicked: Mirror.unpair(
                                           win.device.id) }
                    }
                }

                // Mirror pane: honest about the platform.
                GroupedSection { title: qsTr("Screen Mirroring")
                    Row2 { icon: "mirror"
                        label: Mirror.mirrorToolAvailable
                            ? qsTr("Mirror this phone over USB")
                            : qsTr("Screen mirroring unavailable")
                        detail: Mirror.mirrorToolAvailable
                            ? qsTr("Uses scrcpy with the phone "
                                   + "connected by USB.")
                            : qsTr("KDE Connect cannot mirror "
                                   + "the phone screen, and "
                                   + "scrcpy is not installed. "
                                   + "Notifications, clipboard "
                                   + "and file sending below "
                                   + "still work over Wi-Fi.")
                        GlassButton {
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("Start Mirroring")
                            primary: true
                            enabled: Mirror.mirrorToolAvailable
                                     && win.device !== null
                            onClicked: Mirror.startMirror(
                                           win.device.id) } }
                }

                GroupedSection { title: qsTr("Notifications")
                    visible: win.device && win.device.paired
                    Row2 { icon: "bell"
                        label: qsTr("Phone notifications")
                        detail: qsTr("Show this phone's "
                                     + "notifications on "
                                     + "Vision OS.")
                        GlassToggle {
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("Phone notifications")
                            on: win.device
                                ? win.device.notifications
                                : false
                            onToggled: value =>
                                Mirror.setPlugin(
                                    win.device.id,
                                    "notifications", value) } }
                }

                GroupedSection { title: qsTr("Clipboard")
                    visible: win.device && win.device.paired
                    Row2 { icon: "copy"
                        label: qsTr("Shared clipboard")
                        detail: qsTr("Copy on one device, "
                                     + "paste on the other.")
                        GlassToggle {
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("Shared clipboard")
                            on: win.device
                                ? win.device.clipboard : false
                            onToggled: value =>
                                Mirror.setPlugin(
                                    win.device.id,
                                    "clipboard", value) } }
                }

                GroupedSection { title: qsTr("Send to Phone")
                    visible: win.device && win.device.paired
                    Row2 { icon: "share"
                        label: qsTr("Send a file")
                        detail: win.device
                                && win.device.reachable
                            ? qsTr("The file arrives in KDE "
                                   + "Connect on the phone.")
                            : qsTr("Phone is not reachable "
                                   + "right now.")
                        GlassButton {
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("Send File…")
                            enabled: win.device
                                     && win.device.reachable
                                     && win.device.share
                            onClicked: fileDialog.open() } }
                    Rectangle { height: 1
                                color: Theme.separator
                                x: 52; width: parent.width - 52 }
                    Item { width: parent.width; height: 52
                        GlassTextField { id: sendTextField
                            anchors.left: parent.left
                            anchors.leftMargin: 52
                            anchors.right: sendTextBtn.left
                            anchors.rightMargin: 10
                            anchors.verticalCenter:
                                parent.verticalCenter
                            placeholder:
                                qsTr("Text or a link") }
                        GlassButton { id: sendTextBtn
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("Send")
                            enabled: win.device
                                     && win.device.reachable
                                     && sendTextField.text
                                            .trim().length > 0
                            onClicked: {
                                Mirror.sendText(win.device.id,
                                                sendTextField.text)
                                sendTextField.text = "" } } }
                    Row2 { icon: "bell"
                        label: qsTr("Ping phone")
                        detail: qsTr("Send a test notification "
                                     + "to the phone.")
                        GlassButton {
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("Ping")
                            enabled: win.device
                                     && win.device.reachable
                            onClicked: Mirror.ping(
                                           win.device.id) } }
                }
            }
        }

        // Status / error banner, never silent.
        Rectangle { id: banner
            visible: Mirror.status.length > 0
                     || Mirror.error.length > 0
            anchors.bottom: parent.bottom
            anchors.left: parent.left; anchors.right: parent.right
            height: 44
            color: Theme.grouped
            Rectangle { anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 1; color: Theme.separator }
            Text { anchors.left: parent.left
                   anchors.leftMargin: Theme.pageMargin
                   anchors.right: dismissBtn.left
                   anchors.rightMargin: 10
                   anchors.verticalCenter: parent.verticalCenter
                   elide: Text.ElideRight
                   text: Mirror.error.length > 0
                         ? Mirror.error : Mirror.status
                   color: Mirror.error.length > 0
                          ? Theme.dangerText : Theme.text
                   font.family: Theme.font
                   font.pixelSize: Theme.callout }
            GlassButton { id: dismissBtn; small: true
                label: qsTr("Dismiss")
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                onClicked: Mirror.clearMessage() }
        }
    }

    component Row2: Item {
        id: row2
        property string icon: ""
        property string label: ""
        property string detail: ""
        default property alias control: controlSlot.data
        width: parent ? parent.width : 600
        height: Math.max(56, rowCol.implicitHeight + 18)
        GlassIcon { name: row2.icon; size: 18
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.muted }
        Column { id: rowCol
                 anchors.left: parent.left
                 anchors.leftMargin: 52
                 anchors.right: controlSlot.left
                 anchors.rightMargin: 12
                 anchors.verticalCenter: parent.verticalCenter
                 spacing: 1
            Text { width: parent.width; elide: Text.ElideRight
                   text: row2.label
                   color: Theme.text
                   font.family: Theme.font
                   font.pixelSize: Theme.fontSize }
            Text { width: parent.width; wrapMode: Text.Wrap
                   text: row2.detail
                   color: Theme.muted
                   font.family: Theme.font
                   font.pixelSize: Theme.callout } }
        Item { id: controlSlot
               anchors.right: parent.right
               anchors.rightMargin: 14
               anchors.verticalCenter: parent.verticalCenter
               width: childrenRect.width
               height: 36 }
    }

    FileDialog { id: fileDialog
        title: qsTr("Send File to Phone")
        onAccepted: if (win.device)
                        Mirror.sendFile(win.device.id,
                                        selectedFile.toString()) }
}
