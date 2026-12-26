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
        { title: qsTr("Edit"), items: [
            { label: qsTr("Cut"), action: "app:cut" },
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"),
              action: "app:select-all" } ] },
        // batch992 F5: Device verbs carry their real state --
        // inapplicable items are disabled in the menu, and the
        // handler re-checks the same gate (never fires blind).
        { title: qsTr("Device"), items: [
            { label: qsTr("Ring Phone"), action: "app:ring",
              enabled: win.canRing },
            { label: qsTr("Ping Phone"), action: "app:ping",
              enabled: win.canRing },
            { label: qsTr("Send File…"), action: "app:send-file",
              enabled: win.canSendFile } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Mirroring"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh" && !Mirror.scanning)
            Mirror.refresh()
        else if (actionId === "ring" && win.canRing)
            Mirror.ring(win.device.id)
        else if (actionId === "ping" && win.canRing)
            Mirror.ping(win.device.id)
        else if (actionId === "send-file" && win.canSendFile)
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
    // batch992 F4: selection is explicit only. The old fallback
    // to the first device silently retargeted hero/Ring/Unpair
    // to a different phone when the selected one vanished.
    // First appearance auto-selects the paired-first head ONCE
    // (backend orders paired+reachable first); after that a
    // vanished selection clears with a note, never retargets.
    property bool _autoSelected: false
    property string selectionNote: ""
    readonly property var device: {
        for (var i = 0; i < Mirror.devices.length; ++i)
            if (Mirror.devices[i].id === win.selectedId)
                return Mirror.devices[i]
        return null
    }
    readonly property bool canRing: win.device !== null
        && win.device.paired && win.device.reachable
        && !Mirror.busy
    readonly property bool canSendFile: win.canRing
        && win.device.share
    readonly property bool canMirror: win.device !== null
        && win.device.paired && win.device.reachable
        && Mirror.mirrorToolAvailable && !Mirror.busy
    property string pendingSendText: ""
    function selectDevice(id) {
        win.selectedId = id
        win.selectionNote = ""
    }
    function moveSelection(current, dir) {
        var list = win.pairedDevices.concat(win.nearbyDevices)
        if (list.length === 0) return
        var idx = -1
        for (var i = 0; i < list.length; ++i)
            if (current && list[i].id === current.id) idx = i
        var next = Math.max(0, Math.min(list.length - 1,
                                        idx + dir))
        win.selectDevice(list[next].id)
    }
    function openDeviceMenu(d, x, y, item) {
        // batch992 F2: only applicable verbs are listed
        // (inapplicable removed, never faded -- Pratik rule).
        var items = []
        if (!d.paired)
            items.push({ label: qsTr("Pair"), id: "pair" })
        if (d.paired && d.reachable && !Mirror.busy) {
            items.push({ label: qsTr("Ring Phone"), id: "ring" })
            items.push({ label: qsTr("Ping Phone"), id: "ping" })
        }
        if (d.paired && d.reachable && d.share && !Mirror.busy)
            items.push({ label: qsTr("Send File…"),
                         id: "send-file" })
        if (d.paired) {
            if (items.length > 0) items.push({ separator: true })
            items.push({ label: qsTr("Unpair"), id: "unpair",
                         danger: true })
        }
        deviceMenu.deviceId = d.id
        deviceMenu.model = items
        var p = item.mapToItem(win.contentItem, x, y)
        deviceMenu.openAt(p.x, p.y)
    }
    function sendTextNow() {
        if (!win.canSendFile
                || sendTextField.text.trim().length === 0)
            return
        // batch992 F6: keep the text until the backend reports
        // success; a failed send must not destroy the message.
        win.pendingSendText = sendTextField.text
        Mirror.sendText(win.device.id, sendTextField.text)
    }
    function ensureVisible(flick, item) {
        // batch992 F9: Tab focus below the fold scrolls into
        // view instead of activating an unseen control.
        if (!flick || !item) return
        var p = item.mapToItem(flick.contentItem, 0, 0)
        var top = p.y, bottom = p.y + item.height
        if (top < flick.contentY)
            flick.contentY = Math.max(0, top - 12)
        else if (bottom > flick.contentY + flick.height)
            flick.contentY = Math.min(
                Math.max(0, flick.contentHeight - flick.height),
                bottom - flick.height + 12)
    }
    Connections {
        target: Mirror
        function onChanged() {
            if (win.selectedId !== "" && !win.device) {
                win.selectedId = ""
                win.selectionNote = qsTr(
                    "The selected phone is no longer "
                    + "available. Choose a phone to continue.")
            } else if (!win._autoSelected
                       && Mirror.devices.length > 0) {
                win._autoSelected = true
                win.selectedId = Mirror.devices[0].id
            }
        }
        function onSendTextFinished(ok) {
            if (ok && sendTextField.text
                    === win.pendingSendText)
                sendTextField.text = ""
            win.pendingSendText = ""
        }
    }
    // batch992 F9: focused content control scrolls into view.
    onActiveFocusItemChanged: {
        var item = win.activeFocusItem
        for (var p = item; p; p = p.parent)
            if (p === contentCol) {
                win.ensureVisible(contentFlick, item); break }
    }
    Shortcut { sequence: "Ctrl+R"
               enabled: !Mirror.scanning
               onActivated: Mirror.refresh() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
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
            activeFocusOnTab: true
            Column { id: sideCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.sidebarPad
                anchors.rightMargin: Theme.sidebarPad
                spacing: 1
                Text { visible: win.pairedDevices.length > 0
                       text: win.pairedDevices.length > 1
                           ? qsTr("MY PHONES")
                           : qsTr("MY PHONE")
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
        GlassScrollBar { target: sideFlick
            anchors.right: parent.right
            anchors.top: sideFlick.top
            anchors.bottom: sideFlick.bottom }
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
                enabled: !Mirror.scanning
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
            if (row.activeFocus) {
                Theme.noteFocusArrival()
                win.ensureVisible(sideFlick, row)
            } else { row._keyHeld = false; row._heldKey = 0 }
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
                   // batch711: device name is LAN-peer text;
                   // PlainText so markup never parses/fetches.
                   textFormat: Text.PlainText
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
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        Theme.noteMouseFocus()
                        row.forceActiveFocus()
                        row.select()
                        if (mouse.button === Qt.RightButton)
                            win.openDeviceMenu(row.device,
                                               mouse.x, mouse.y,
                                               row) }
                    // batch992 F2: double-click pairs a nearby
                    // phone, rings a paired reachable one.
                    onDoubleClicked: {
                        if (!row._usable || Mirror.busy) return
                        row.select()
                        if (!row.device.paired)
                            Mirror.pair(row.device.id)
                        else if (row.device.reachable)
                            Mirror.ring(row.device.id) } }
        // Truncated names name themselves on hover (F3).
        GlassTooltip { text: row._valid ? row.device.name : ""
                       shown: rowArea.containsMouse
                              && nameText.truncated }
        // batch992 F2: drop a file on the row to send it
        // (paired + reachable + share only, same gate as
        // the Send File button).
        DropArea { anchors.fill: parent
            enabled: row._usable && row.device.paired
                     && row.device.reachable
                     && row.device.share && !Mirror.busy
            onDropped: drop => {
                if (drop.hasUrls && drop.urls.length > 0) {
                    row.select()
                    Mirror.sendFile(row.device.id,
                                    drop.urls[0].toString())
                    drop.acceptProposedAction() } } }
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
            activeFocusOnTab: true
            // batch992 F9: PageUp/PageDown/Home/End scroll.
            Keys.onPressed: event => {
                var page = contentFlick.height * 0.9
                var maxY = Math.max(0,
                    contentFlick.contentHeight
                    - contentFlick.height)
                if (event.key === Qt.Key_PageDown) {
                    contentFlick.contentY = Math.min(
                        maxY, contentFlick.contentY + page)
                    event.accepted = true
                } else if (event.key === Qt.Key_PageUp) {
                    contentFlick.contentY = Math.max(
                        0, contentFlick.contentY - page)
                    event.accepted = true
                } else if (event.key === Qt.Key_Home) {
                    contentFlick.contentY = 0
                    event.accepted = true
                } else if (event.key === Qt.Key_End) {
                    contentFlick.contentY = maxY
                    event.accepted = true } }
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
                        // batch992 F10: battery lives in the
                        // sidebar row + status line, not also
                        // duplicated inside the phone outline.
                    Text { anchors.horizontalCenter:
                               parent.horizontalCenter
                           width: Math.min(parent.width, 440)
                           horizontalAlignment:
                               Text.AlignHCenter
                           elide: Text.ElideRight
                           // batch711: peer-chosen name, see
                           // DeviceRow -- PlainText, never
                           // AutoText markup/img fetch.
                           textFormat: Text.PlainText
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
                           text: win.selectionNote.length > 0
                               ? win.selectionNote
                               : win.device
                               ? win.statusText(win.device)
                                   + (win.batteryText(win.device)
                                      ? " · "
                                        + win.batteryText(
                                              win.device)
                                      : "")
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
                            enabled: !Mirror.busy
                            onClicked: Mirror.pair(win.device.id) }
                        GlassButton {
                            visible: win.device
                                     && win.device.paired
                                     && win.device.reachable
                            label: qsTr("Ring Phone")
                            enabled: win.canRing
                            onClicked: Mirror.ring(win.device.id) }
                        GlassButton {
                            visible: win.device
                                     && win.device.paired
                            label: qsTr("Unpair")
                            danger: true
                            enabled: !Mirror.busy
                            // batch992 F3: destructive verb
                            // confirms first, naming the phone.
                            onClicked: unpairAlert.open() }
                    }
                }

                // Mirror pane: honest about the platform.
                // batch992 F10: no device = no mirroring
                // section at all (removed, not faded).
                GroupedSection { title: qsTr("Screen Mirroring")
                    visible: win.device !== null
                    SettingsRow { icon: "mirror"; last: true
                        label: Mirror.mirrorToolAvailable
                            ? qsTr("Mirror this phone over USB")
                            : qsTr("Screen mirroring unavailable")
                        detail: Mirror.mirrorToolAvailable
                            ? qsTr("Uses scrcpy with this phone "
                                   + "connected by USB with USB "
                                   + "debugging on.")
                            : qsTr("KDE Connect cannot mirror "
                                   + "the phone screen, and "
                                   + "scrcpy is not installed. "
                                   + "Notifications, clipboard "
                                   + "and file sending below "
                                   + "still work over Wi-Fi.")
                        GlassButton {
                            label: qsTr("Start Mirroring")
                            primary: true
                            enabled: win.canMirror
                            onClicked: Mirror.startMirror(
                                           win.device.id) } }
                }

                GroupedSection { title: qsTr("Notifications")
                    visible: win.device && win.device.paired
                    SettingsRow { icon: "bell"; last: true
                        label: qsTr("Phone notifications")
                        detail: qsTr("Show this phone's "
                                     + "notifications on "
                                     + "Vision OS.")
                        GlassToggle {
                            label: qsTr("Phone notifications")
                            enabled: !Mirror.busy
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
                    SettingsRow { icon: "copy"; last: true
                        label: qsTr("Shared clipboard")
                        detail: qsTr("Copy on one device, "
                                     + "paste on the other.")
                        GlassToggle {
                            label: qsTr("Shared clipboard")
                            enabled: !Mirror.busy
                            on: win.device
                                ? win.device.clipboard : false
                            onToggled: value =>
                                Mirror.setPlugin(
                                    win.device.id,
                                    "clipboard", value) } }
                }

                // batch992 F8: Share has its own toggle, so
                // Send File can actually be enabled from here.
                GroupedSection { title: qsTr("File Sharing")
                    visible: win.device && win.device.paired
                    SettingsRow { icon: "share"; last: true
                        label: qsTr("File sharing")
                        detail: qsTr("Send files and text to "
                                     + "this phone.")
                        GlassToggle {
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("File sharing")
                            enabled: !Mirror.busy
                            on: win.device
                                ? win.device.share : false
                            onToggled: value =>
                                Mirror.setPlugin(
                                    win.device.id,
                                    "share", value) } }
                }

                GroupedSection { title: qsTr("Send to Phone")
                    visible: win.device && win.device.paired
                    SettingsRow { icon: "share"
                        label: qsTr("Send a file")
                        detail: !win.device
                                || !win.device.reachable
                            ? qsTr("Phone is not reachable "
                                   + "right now.")
                            : !win.device.share
                              ? qsTr("Turn on File sharing "
                                     + "above to send files.")
                              : qsTr("The file arrives in KDE "
                                     + "Connect on the phone.")
                        GlassButton {
                            label: qsTr("Send File…")
                            enabled: win.canSendFile
                            onClicked: fileDialog.open() } }
                    Item { width: parent.width; height: 52
                        Rectangle { height: 1
                                    color: Theme.separator
                                    x: 52
                                    y: parent.height - 1
                                    width: parent.width - 66 }
                        GlassTextField { id: sendTextField
                            anchors.left: parent.left
                            anchors.leftMargin: 52
                            anchors.right: sendTextBtn.left
                            anchors.rightMargin: 10
                            anchors.verticalCenter:
                                parent.verticalCenter
                            enabled: win.canSendFile
                            placeholder: win.device
                                && !win.device.share
                                ? qsTr("Turn on File sharing "
                                       + "to send text")
                                : qsTr("Text or a link")
                            onAccepted: win.sendTextNow() }
                        GlassButton { id: sendTextBtn
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter:
                                parent.verticalCenter
                            label: qsTr("Send")
                            enabled: win.canSendFile
                                     && sendTextField.text
                                            .trim().length > 0
                            onClicked: win.sendTextNow() } } }
                    SettingsRow { icon: "bell"; last: true
                        label: qsTr("Ping phone")
                        detail: qsTr("Send a test notification "
                                     + "to the phone.")
                        GlassButton {
                            label: qsTr("Ping")
                            enabled: win.canRing
                            onClicked: Mirror.ping(
                                           win.device.id) } }
                }
            }
        }

        GlassScrollBar { target: contentFlick
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: contentFlick.bottom }
        // batch992 F2: drop a file anywhere on the content
        // to send it to the selected phone (same gate).
        DropArea { anchors.fill: parent
            enabled: win.canSendFile
            onDropped: drop => {
                if (drop.hasUrls && drop.urls.length > 0) {
                    Mirror.sendFile(win.device.id,
                                    drop.urls[0].toString())
                    drop.acceptProposedAction() } } }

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
                   // batch711: error carries kdeconnect-cli
                   // stderr verbatim, status embeds a sent
                   // file's name -- PlainText, never markup.
                   textFormat: Text.PlainText
                   text: Mirror.error.length > 0
                         ? Mirror.error : Mirror.status
                   color: Mirror.error.length > 0
                          ? Theme.dangerText : Theme.text
                   font.family: Theme.font
                   font.pixelSize: Theme.callout }
            Timer { id: bannerTimer; interval: 6000
                running: Mirror.status.length > 0
                         && Mirror.error.length === 0
                onTriggered: Mirror.clearMessage() }
            GlassButton { id: dismissBtn; small: true
                label: qsTr("Dismiss")
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                onClicked: Mirror.clearMessage() }
        }
    }


    GlassContextMenu { id: deviceMenu
        property string deviceId: ""
        onTriggered: (index, id) => {
            if (id === "pair") Mirror.pair(deviceMenu.deviceId)
            else if (id === "ring" && win.canRing)
                Mirror.ring(deviceMenu.deviceId)
            else if (id === "ping" && win.canRing)
                Mirror.ping(deviceMenu.deviceId)
            else if (id === "send-file" && win.canSendFile)
                fileDialog.open()
            else if (id === "unpair") unpairAlert.open() } }
    // batch992 F3: unpair confirmation naming the exact phone.
    GlassAlert { id: unpairAlert
        title: win.device
            ? qsTr("Unpair %1?").arg(win.device.name)
            : qsTr("Unpair phone?")
        message: qsTr("This phone will no longer connect to "
                      + "this computer until you pair again.")
        confirmLabel: qsTr("Unpair")
        destructive: true
        onConfirmed: if (win.device && !Mirror.busy)
                         Mirror.unpair(win.device.id) }

    FileDialog { id: fileDialog
        // batch992: dialog re-checks the gate on accept.

        title: qsTr("Send File to Phone")
        onAccepted: if (win.canSendFile)
                        Mirror.sendFile(win.device.id,
                                        selectedFile.toString()) }
}
