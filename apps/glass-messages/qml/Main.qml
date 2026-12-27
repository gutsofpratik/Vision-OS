import QtQuick
import QtQuick.Window
import GlassUI
import GlassMessages
// Messages (frontend597, testing594 F1-F14): local-only
// conversations. Material law: pure contentSurface detail, one
// heavily frosted flush GlassSidebar (wallpaper colour carries
// it, Clear truly clear / Tinted firmer via Theme.sidebarGlass),
// window transparent so the sidebar pane cut-out works. Delete
// confirms and honours the backend return, drafts are
// per-conversation, backend errors surface in-window, search
// never hides the open conversation, bubbles are PlainText and
// hug their text. No invented options: only what the local
// backend actually does is offered.
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Messages")
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    sidebarPaneWidth: win.sidebarWidth
    appId: "org.glassos.Messages"; appName: qsTr("Messages")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Conversation"), action: "app:new" },
            { label: qsTr("Delete Conversation…"), action: "app:delete" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Find"), action: "app:find" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Messages"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "new") win.focusNew()
        else if (actionId === "delete") win.requestDelete()
        else if (actionId === "find") searchField.forceActiveFocus()
    }

    readonly property int sidebarWidth: win.width < 640
        ? Math.max(148, Math.round(win.width * 0.36)) : 300
    property string query: ""
    property var shown: []
    property int resultCount: 0
    property string selectedId: ""
    property string selectedName: ""
    property var msgs: []
    property var drafts: ({})
    property string notice: ""
    property bool _forceBottom: false
    property bool _stickBottom: true

    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    Component.onCompleted: { win.applyPrefs(); win.refresh(true) }

    function preview(c) {
        var m = c.messages || []
        return m.length > 0 ? String(m[m.length - 1].text)
                            : qsTr("No messages")
    }
    function badgeTime(c) {
        var m = c.messages || []
        if (m.length === 0) return ""
        var ts = String(m[m.length - 1].ts || "")
        var today = Qt.formatDate(new Date(), "yyyy-MM-dd")
        if (ts.indexOf(today) === 0 && ts.length >= 16)
            return ts.slice(11, 16)
        return ts.length >= 10 ? ts.slice(0, 10) : ts
    }
    function timeOnly(ts) {
        var s = String(ts || "")
        return s.length >= 16 ? s.slice(11, 16) : s
    }
    function allConvs() { return Messages.conversations || [] }
    function nearBottom() {
        return msgFlick.contentHeight <= msgFlick.height + 1
            || msgFlick.contentY
               >= msgFlick.contentHeight - msgFlick.height - 32
    }
    function scrollBottom() {
        msgFlick.contentY = Math.max(0,
            msgFlick.contentHeight - msgFlick.height)
    }
    function refresh(forceBottom) {
        var near = win.nearBottom()
        var results = Messages.search(win.query)
        win.resultCount = results.length
        var list = results.slice()
        // The open conversation stays visible (pinned first)
        // even when the search filters it out.
        if (win.selectedId.length > 0) {
            var found = false
            for (var i = 0; i < list.length; ++i)
                if (list[i].id === win.selectedId) found = true
            if (!found) {
                var all = win.allConvs()
                for (var j = 0; j < all.length; ++j)
                    if (all[j].id === win.selectedId) {
                        list.unshift(all[j]); break
                    }
            }
        }
        win.shown = list
        win.msgs = win.selectedId.length > 0
            ? Messages.messagesFor(win.selectedId) : []
        // Never yank a reader who scrolled up; only follow
        // when already at the bottom or explicitly forced
        // (open conversation / own send). _stickBottom also
        // covers delegate layout landing after this call
        // (opening a long thread grows contentHeight later).
        win._stickBottom = !!(forceBottom || near)
        if (win._stickBottom)
            Qt.callLater(win.scrollBottom)
    }
    function saveDraft() {
        if (win.selectedId.length === 0) return
        var d = Object.assign({}, win.drafts)
        d[win.selectedId] = composeField.text
        win.drafts = d
    }
    function openConv(c) {
        if (!c || !c.id) return
        if (c.id !== win.selectedId) {
            win.saveDraft()
            win.selectedId = c.id; win.selectedName = c.name
            composeField.text = win.drafts[c.id] || ""
        }
        win.notice = ""
        win.refresh(true)
    }
    function focusNew() {
        newField.forceActiveFocus(); newField.selectAll()
    }
    function createConversation() {
        var name = newField.text.trim()
        if (name.length === 0) {
            win.notice = qsTr("Enter a name for the new conversation first.")
            win.focusNew(); return
        }
        var all = win.allConvs()
        for (var i = 0; i < all.length; ++i) {
            if (String(all[i].name).trim().toLowerCase()
                    === name.toLowerCase()) {
                newField.text = ""
                if (searchField.text.length > 0) searchField.text = ""
                win.openConv(all[i])
                win.notice = qsTr("A conversation named “%1” already exists — opened it instead.").arg(all[i].name)
                return
            }
        }
        var id = Messages.createConversation(name)
        if (id.length > 0) {
            win.notice = ""; newField.text = ""
            // A conversation created under an active search
            // must be visible: clear the filter.
            if (searchField.text.length > 0) searchField.text = ""
            win.saveDraft()
            win.selectedId = id; win.selectedName = name
            composeField.text = ""
            win.refresh(true)
            composeField.forceActiveFocus()
        } else if (Messages.error.length === 0) {
            win.notice = qsTr("The conversation could not be created.")
        }
        // On save failure Messages.error shows in the banner
        // and the typed name stays in the field.
    }
    function send() {
        if (win.selectedId.length === 0
                || composeField.text.trim().length === 0) return
        win._forceBottom = true
        if (Messages.sendMessage(win.selectedId, composeField.text)) {
            composeField.text = ""
            var d = Object.assign({}, win.drafts)
            delete d[win.selectedId]; win.drafts = d
            win.refresh(true)
        } else {
            // Failed send keeps the draft; error banner shows.
            win.refresh(false)
        }
        win._forceBottom = false
    }
    function requestDelete() {
        if (win.selectedId.length > 0) deleteAlert.open()
    }
    function confirmDelete() {
        var id = win.selectedId
        if (id.length === 0) return
        if (Messages.deleteConversation(id)) {
            var d = Object.assign({}, win.drafts)
            delete d[id]; win.drafts = d
            win.selectedId = ""; win.selectedName = ""
            composeField.text = ""; win.notice = ""
            win.refresh(false)
        } else {
            // Honour the return: a failed delete keeps the
            // selection and surfaces Messages.error.
            win.refresh(false)
        }
    }
    Connections { target: Messages
        function onChanged() { win.refresh(win._forceBottom) } }

    Shortcut { sequence: "Ctrl+F"
               onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+N"; onActivated: win.focusNew() }
    Shortcut { sequence: "Escape"
               enabled: win.query.length > 0 && !deleteAlert.shown
                        && !convMenu.shown
               onActivated: searchField.text = "" }
    Shortcut { sequence: "Delete"
               enabled: win.selectedId.length > 0 && !deleteAlert.shown
                        && win.activeFocusItem !== null
                        && win.activeFocusItem.objectName === "convRow"
               onActivated: win.requestDelete() }

    GlassAlert { id: deleteAlert; destructive: true
        title: qsTr("Delete this conversation?")
        message: qsTr("“%1” and its local messages will be removed from this device. This cannot be undone.").arg(win.selectedName)
        confirmLabel: qsTr("Delete")
        onConfirmed: win.confirmDelete() }
    GlassContextMenu { id: convMenu
        model: [{ label: qsTr("Open"), id: "open" },
                { separator: true },
                { label: qsTr("Delete…"), id: "delete", danger: true }]
        onTriggered: (index, id) => {
            if (id === "delete") win.requestDelete()
            else if (id === "open") composeField.forceActiveFocus()
        } }

    // ---- Sidebar: the one transparent, heavily frosted pane,
    // flush full-height; traffic lights live inside it.
    GlassSidebar { id: sidebar; clip: true; scrollEdge: true
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left; width: win.sidebarWidth
        TrafficLights { anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.top: parent.top; anchors.topMargin: 15
                        z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Column { id: sideHeader
            anchors.top: parent.top
            anchors.topMargin: Theme.toolbarHeight + 8
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.right: parent.right; anchors.rightMargin: 10
            spacing: 6
            Row { width: parent.width; spacing: 8
                GlassTextField { id: newField
                    width: parent.width - newBtn.width - 8
                    placeholder: qsTr("New conversation name")
                    onAccepted: win.createConversation() }
                GlassButton { id: newBtn; label: qsTr("New")
                    onClicked: win.createConversation() } }
            Text { visible: win.notice.length > 0
                   width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText; text: win.notice
                   color: Theme.dangerText
                   font.family: Theme.font; font.pixelSize: 11 } }
        Flickable { id: sideFlick; clip: true
            anchors.top: sideHeader.bottom; anchors.topMargin: 8
            anchors.bottom: deleteBtn.top; anchors.bottomMargin: 8
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.right: parent.right; anchors.rightMargin: 10
            contentHeight: sideCol.height
            boundsBehavior: Flickable.StopAtBounds
            Column { id: sideCol; width: sideFlick.width; spacing: 2
                EmptyState { width: parent.width
                    visible: win.resultCount === 0
                    glyph: "○"
                    title: win.query.trim().length > 0
                        ? qsTr("No results") : qsTr("No conversations")
                    detail: win.query.trim().length > 0
                        ? qsTr("No conversations match “%1”.").arg(win.query.trim())
                        : qsTr("Start a local conversation above. Nothing is seeded.") }
                Repeater { model: win.shown
                    // Two-line conversation row (mac Messages):
                    // name + preview + time. SidebarItem is a
                    // single-line label, so its preview overlapped
                    // the badge at narrow widths and rendered
                    // AutoText; this row is PlainText throughout.
                    Item { id: rowItem
                        required property var modelData
                        objectName: "convRow"
                        readonly property bool isSidebarItem: true
                        readonly property string label: modelData.name
                            + "\n" + win.preview(modelData)
                        readonly property bool selected:
                            win.selectedId === modelData.id
                        width: parent ? parent.width : 280; height: 44
                        activeFocusOnTab: true
                        function move(dir) {
                            if (!rowItem.parent) return
                            var first = null, last = null
                            var prev = null, next = null
                            var seenSelf = false
                            var kids = rowItem.parent.children
                            for (var i = 0; i < kids.length; ++i) {
                                var c = kids[i]
                                if (c.objectName !== "convRow"
                                        || !c.visible) continue
                                if (!first) first = c
                                last = c
                                if (c === rowItem) seenSelf = true
                                else if (!seenSelf) prev = c
                                else if (!next) next = c
                            }
                            var target = dir === 0 ? first
                                : dir === 2 ? last
                                : dir < 0 ? prev : next
                            if (target && target !== rowItem) {
                                target.forceActiveFocus()
                                win.openConv(target.modelData)
                            }
                        }
                        Keys.onPressed: event => {
                            Theme.noteKeyboard()
                            if (event.key === Qt.Key_Up) rowItem.move(-1)
                            else if (event.key === Qt.Key_Down)
                                rowItem.move(1)
                            else if (event.key === Qt.Key_Home)
                                rowItem.move(0)
                            else if (event.key === Qt.Key_End)
                                rowItem.move(2)
                            else if (event.key === Qt.Key_Space
                                     || event.key === Qt.Key_Return
                                     || event.key === Qt.Key_Enter)
                                win.openConv(rowItem.modelData)
                            else return
                            event.accepted = true
                        }
                        onActiveFocusChanged:
                            if (rowItem.activeFocus)
                                Theme.noteFocusArrival()
                        Rectangle { anchors.fill: parent
                            radius: Theme.sidebarRowRadius
                            color: rowItem.selected
                                ? (rowArea.pressed
                                   ? Qt.darker(Theme.accent, 1.12)
                                   : Theme.accent)
                                : rowArea.pressed
                                  ? Theme.sidebarSelection
                                  : rowArea.containsMouse
                                    ? Theme.hover : "transparent"
                            Behavior on color { ColorAnimation {
                                duration: Theme.sidebarFadeMs } } }
                        Rectangle { anchors.fill: parent
                            visible: rowItem.activeFocus
                                     && Theme.keyboardNavigation
                            radius: Theme.sidebarRowRadius
                            color: "transparent"
                            border.width: 2
                            border.color: Theme.focusRing }
                        Text { id: rowTime
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.top: parent.top; anchors.topMargin: 7
                            textFormat: Text.PlainText
                            text: win.badgeTime(rowItem.modelData)
                            color: rowItem.selected
                                ? Theme.accentInk : Theme.muted
                            font.family: Theme.font; font.pixelSize: 11 }
                        Text { anchors.left: parent.left
                               anchors.leftMargin: 10
                               anchors.right: rowTime.left
                               anchors.rightMargin: 8
                               anchors.top: parent.top
                               anchors.topMargin: 5
                               elide: Text.ElideRight
                               textFormat: Text.PlainText
                               text: rowItem.modelData.name
                               color: rowItem.selected
                                   ? Theme.accentInk : Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.sidebarFontSize
                               font.weight: Font.DemiBold }
                        Text { anchors.left: parent.left
                               anchors.leftMargin: 10
                               anchors.right: parent.right
                               anchors.rightMargin: 10
                               anchors.top: parent.top
                               anchors.topMargin: 24
                               elide: Text.ElideRight
                               textFormat: Text.PlainText
                               text: win.preview(rowItem.modelData)
                               color: rowItem.selected
                                   ? Theme.accentInk : Theme.muted
                               font.family: Theme.font
                               font.pixelSize: 12 }
                        MouseArea { id: rowArea; anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                                             | Qt.RightButton
                                             | Qt.MiddleButton
                            cursorShape: Qt.ArrowCursor
                            onClicked: mouse => {
                                Theme.noteMouseFocus()
                                if (!rowItem.activeFocus)
                                    rowItem.forceActiveFocus()
                                win.openConv(rowItem.modelData)
                                if (mouse.button === Qt.RightButton) {
                                    var p = rowItem.mapToItem(
                                        null, mouse.x, mouse.y)
                                    convMenu.openAt(p.x, p.y)
                                } }
                            onDoubleClicked: {
                                win.openConv(rowItem.modelData)
                                composeField.forceActiveFocus() } }
                        Accessible.role: Accessible.ListItem
                        Accessible.name: rowItem.modelData.name + ", "
                                         + win.preview(rowItem.modelData)
                        Accessible.selected: rowItem.selected
                        Accessible.focusable: true
                        Accessible.onPressAction:
                            win.openConv(rowItem.modelData)
                    } } } }
        GlassScrollBar { target: sideFlick; mode: "always"
            anchors.right: parent.right
            anchors.top: sideFlick.top
            anchors.bottom: sideFlick.bottom }
        GlassButton { id: deleteBtn
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.bottom: parent.bottom; anchors.bottomMargin: 12
            width: Math.min(implicitWidth, sidebar.width - 20)
            label: sidebar.width < 200 ? qsTr("Delete")
                                       : qsTr("Delete conversation")
            enabled: win.selectedId.length > 0
            onClicked: win.requestDelete() }
    }

    // ---- Detail: pure opaque content surface.
    Item { id: content
        anchors.left: sidebar.right; anchors.right: parent.right
        anchors.top: parent.top; anchors.bottom: parent.bottom
        Rectangle { anchors.fill: parent; z: -1
                    color: Theme.contentSurface }
        GlassPanel { id: toolbar
            anchors.top: parent.top; anchors.left: parent.left
            anchors.right: parent.right
            height: Theme.toolbarHeight; radius: 0; z: 2
            Text { anchors.left: parent.left; anchors.leftMargin: 16
                   anchors.verticalCenter: parent.verticalCenter
                   width: Math.max(0, parent.width
                                   - searchField.width - 48)
                   elide: Text.ElideRight; textFormat: Text.PlainText
                   text: qsTr("Messages"); color: Theme.text
                   font.family: Theme.font; font.pixelSize: 15
                   font.bold: true }
            GlassTextField { id: searchField
                anchors.right: parent.right; anchors.rightMargin: 54
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(120, Math.min(220, content.width - 140))
                search: true; clearButton: true
                placeholder: qsTr("Search conversations")
                onTextChanged: { win.query = text; win.refresh(false) } } }
        Text { id: headerName
            anchors.top: toolbar.bottom; anchors.topMargin: 10
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            elide: Text.ElideRight; textFormat: Text.PlainText
            color: Theme.text
            font.family: Theme.font; font.pixelSize: 15; font.bold: true
            text: win.selectedName.length > 0 ? win.selectedName
                : qsTr("Pick or start a conversation") }
        Text { id: headerSub
            anchors.top: headerName.bottom; anchors.topMargin: 2
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            elide: Text.ElideRight; textFormat: Text.PlainText
            color: Theme.muted
            font.family: Theme.font; font.pixelSize: 11
            text: qsTr("Local only — no network delivery yet") }
        Rectangle { id: errorBanner
            anchors.top: headerSub.bottom
            anchors.topMargin: visible ? 8 : 0
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            visible: Messages.error.length > 0
            height: visible ? errorText.height + 16 : 0
            radius: 10
            color: Qt.rgba(Theme.danger.r, Theme.danger.g,
                           Theme.danger.b, 0.14)
            border.width: 1; border.color: Theme.hairline
            Text { id: errorText; x: 12; y: 8
                   width: parent.width - 24; wrapMode: Text.Wrap
                   textFormat: Text.PlainText; text: Messages.error
                   color: Theme.dangerText
                   font.family: Theme.font
                   font.pixelSize: Theme.fontSize
                   Accessible.role: Accessible.AlertMessage
                   Accessible.name: Messages.error } }
        Flickable { id: msgFlick; clip: true
            anchors.top: errorBanner.bottom; anchors.topMargin: 8
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.bottom: composeRow.top; anchors.bottomMargin: 8
            contentHeight: msgCol.height
            boundsBehavior: Flickable.StopAtBounds
            onContentHeightChanged:
                if (win._stickBottom) win.scrollBottom()
            onContentYChanged:
                if (!win.nearBottom()) win._stickBottom = false
            Column { id: msgCol; width: msgFlick.width; spacing: 8
                EmptyState { width: Math.min(340, parent.width)
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: win.selectedId.length === 0
                             || win.msgs.length === 0
                    glyph: "○"
                    title: win.selectedId.length === 0
                        ? qsTr("No conversation selected")
                        : qsTr("No messages yet")
                    detail: win.selectedId.length === 0
                        ? qsTr("Pick a conversation on the left or start a new one.")
                        : qsTr("Write the first local message below.") }
                Repeater { model: win.msgs
                    Item { id: msgItem; required property var modelData
                           width: msgCol.width
                           height: bubble.height + 18
                        TextMetrics { id: metrics
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            text: msgItem.modelData.text }
                        Rectangle { id: bubble; radius: 14
                            color: Theme.accent
                            width: Math.min(440, msgCol.width * 0.8,
                                            metrics.width + 30)
                            height: bubbleText.height + 18
                            anchors.right: parent.right
                            Text { id: bubbleText; x: 12; y: 9
                                   width: parent.width - 24
                                   wrapMode: Text.Wrap
                                   textFormat: Text.PlainText
                                   color: "white"
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   text: msgItem.modelData.text
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: msgItem.modelData.text
                                   Accessible.description:
                                       msgItem.modelData.ts } }
                        Text { anchors.right: parent.right
                               anchors.top: bubble.bottom
                               anchors.topMargin: 2
                               textFormat: Text.PlainText
                               color: Theme.muted
                               font.family: Theme.font; font.pixelSize: 11
                               text: win.timeOnly(msgItem.modelData.ts) } } } } }
        GlassScrollBar { target: msgFlick; mode: "always"
            anchors.right: parent.right
            anchors.top: msgFlick.top
            anchors.bottom: msgFlick.bottom }
        Row { id: composeRow
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.bottom: parent.bottom; anchors.bottomMargin: 12
            spacing: 8
            GlassTextField { id: composeField
                width: parent.width - sendBtn.width - 8
                enabled: win.selectedId.length > 0
                placeholder: qsTr("Write a local message…")
                onAccepted: win.send() }
            GlassButton { id: sendBtn; label: qsTr("Send")
                primary: true
                enabled: win.selectedId.length > 0
                         && composeField.text.trim().length > 0
                onClicked: win.send() } }
    }
}
