pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassSettings
// System Settings, macOS-first: profile + search + grouped sidebar
// with icon chips, quiet 13px grouped inset lists, search-to-row
// (Hinglish included). No Windows layout or naming.
GlassWindow {
    id: win
    // Tall, narrow pane column like the reference, not a wide
    // landscape slab: label and value stay neighbours.
    width: 800; height: 660; minimumWidth: 760; minimumHeight: 560; visible: true; title: qsTr("Settings")
    appId: "org.glassos.Settings"; appName: qsTr("Settings")
    // Sheets/dialogs already exist where grammar needs them (Add
    // User, Change Password, Join Network, Forget Network); no new
    // surface forced. Real back state for the capsule/menu bar:
    canBack: win.history.length > 0
    onBackRequested: win.goBack()
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Search Settings"), action: "app:search" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Back"), action: "app:back" },
            { label: qsTr("General"), action: "app:general" },
            { label: qsTr("Users"), action: "app:users" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Settings"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "search") searchInput.forceActiveFocus()
        else if (actionId === "general") win.goPane("General")
        else if (actionId === "users") win.goPane("Users")
    }
    color: "transparent" // Liquid Glass body from GlassWindow
    // Foreground on an accent fill: the accent picker offers pale
    // colours (yellow/teal) where white text is unreadable.
    readonly property color onAccent: Theme.accentInk
    property string pane: Backend.initialPane
    // Internal pane names stay stable for deep links; the sidebar
    // and header show the video names.
    function displayName(name) {
        return name === "Search" ? qsTr("Spotlight")
             : name === "Privacy" ? qsTr("Privacy & Security")
             : name === "Users" ? qsTr("Users & Groups") : name
    }
    // Auto appearance: Light 07:00-19:00, Dark otherwise, applied
    // live here and persisted via Prefs.dark for every other app
    // (they read it at startup). Re-checked every minute.
    function applyAppearance() {
        var mode = Backend.prefGet("glass-settings-team1",
                                   "appearance-mode", "")
        if (mode !== "auto") return
        var h = new Date().getHours()
        var dark = h >= 19 || h < 7
        if (Prefs.dark !== dark) Prefs.dark = dark
        Theme.dark = dark
    }
    Timer { interval: 60000; repeat: true; running: true
            onTriggered: win.applyAppearance() }
    property var history: []
    property var forwardStack: []
    function goPane(name) {
        if (name === win.pane) return
        win.history = win.history.concat([win.pane])
        win.forwardStack = []
        win.pane = name
    }
    function goBack() {
        if (win.history.length === 0) return
        win.forwardStack = win.forwardStack.concat([win.pane])
        win.pane = win.history[win.history.length - 1]
        win.history = win.history.slice(0, -1)
    }
    function goForward() {
        if (win.forwardStack.length === 0) return
        win.history = win.history.concat([win.pane])
        win.pane = win.forwardStack[win.forwardStack.length - 1]
        win.forwardStack = win.forwardStack.slice(0, -1)
    }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = "#0a84ff" // Settings blue (frame)
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.applyAppearance()
    }
    function openUpdate() {
        win.goPane("General")
        personalPane.openSub("update", qsTr("Software Update"))
    }
    function openResult(label) {
        win.goPane(label.split(" › ")[0])
        search.text = ""
    }
    // Floating sidebar (8px inset); traffic lights live inside it.
    // Soft shadow under it, matching Store (GlassSidebar itself
    // carries only hairline + specular).
    Rectangle { anchors.fill: sidebar
                anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: Theme.radiusCard + 2; color: Theme.shadowSoft
                opacity: Theme.reduceTransparency ? 0 : 0.55 }
    GlassSidebar { id: sidebar
                 anchors.top: parent.top; anchors.bottom: parent.bottom
                 anchors.left: parent.left; anchors.margins: Theme.sidebarInset
                 width: Theme.sidebarWidth
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.top: parent.top; anchors.topMargin: 14; z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Flickable { anchors.fill: parent; clip: true
                    boundsBehavior: Flickable.DragAndOvershootBounds
                    flickDeceleration: 2200
                    contentHeight: sideCol.y + sideCol.implicitHeight + 20
            Column { id: sideCol; anchors.left: parent.left; anchors.right: parent.right
                     anchors.leftMargin: Theme.sidebarPad
                     anchors.rightMargin: Theme.sidebarPad
                     y: 46; spacing: 1
                Item { width: 1; height: 2 }
                Rectangle { id: search; width: parent.width
                                 height: Theme.searchHeight; radius: height / 2
                                 color: Theme.capsule
                                 border.width: 1
                                 border.color: searchInput.activeFocus
                                               ? Theme.focusRing : Theme.hairline
                                 Behavior on border.color {
                                     ColorAnimation {
                                         duration: Theme.fadeMs } }
                                 property alias text: searchInput.text
                    GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"; width: 14; height: 14; color: Theme.muted }
                    TextInput { id: searchInput; anchors.fill: parent
                        anchors.leftMargin: 30
                        anchors.rightMargin: searchInput.text.length > 0
                                             ? 32 : 12
                        verticalAlignment: TextInput.AlignVCenter; clip: true
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        selectionColor: Theme.selection
                        selectedTextColor: Theme.text
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Search settings")
                        onAccepted: {
                            var hits = Backend.search(text)
                            if (hits.length > 0) win.openResult(hits[0])
                        }
                        Keys.onEscapePressed: text = "" }
                    Text { visible: searchInput.text.length === 0
                        anchors.left: parent.left; anchors.leftMargin: 30
                        anchors.right: parent.right; anchors.rightMargin: 12
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Search"); color: Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    Rectangle { id: clearSearchBtn
                        visible: searchInput.text.length > 0
                        width: 18; height: 18; radius: 9
                        anchors.right: parent.right; anchors.rightMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        color: clearSearchArea.pressed ? Theme.selection
                             : clearSearchArea.containsMouse
                             ? Theme.capsuleHover : Theme.off
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.width: clearSearchBtn.activeFocus ? 1 : 0
                        border.color: Theme.focusRing
                        activeFocusOnTab: clearSearchBtn.visible
                        Keys.onSpacePressed: clearSearchBtn.clear()
                        Keys.onReturnPressed: clearSearchBtn.clear()
                        Keys.onEnterPressed: clearSearchBtn.clear()
                        function clear() { searchInput.text = ""
                                           searchInput.forceActiveFocus() }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Clear search")
                        Accessible.onPressAction: clearSearchBtn.clear()
                        GlassIcon { anchors.centerIn: parent; name: "x"
                                    width: 10; height: 10
                                    color: Theme.text }
                        MouseArea { id: clearSearchArea
                                    anchors.fill: parent
                                    anchors.margins: -6
                                    hoverEnabled: true
                                    onClicked: clearSearchBtn.clear() } } }
                Item { id: profileRow; width: parent.width; height: 48
                Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                    color: profileArea.pressed
                           ? Theme.sidebarSelectionHover
                           : profileArea.containsMouse ? Theme.hover
                                                     : "transparent"
                    border.width: profileRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } }
                activeFocusOnTab: true
                Keys.onSpacePressed: win.goPane("Users")
                Keys.onReturnPressed: win.goPane("Users")
                Keys.onEnterPressed: win.goPane("Users")
                Accessible.role: Accessible.Button
                Accessible.name: Backend.userName.length > 0
                    ? qsTr("%1, local account").arg(Backend.userName)
                    : qsTr("Local account")
                Accessible.onPressAction: win.goPane("Users")
                Row { spacing: 10; height: 48; leftPadding: 8
                    Rectangle { width: 40; height: 40; radius: 20
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0; color: Theme.dark ? "#636366" : "#aeaeb2" }
                            GradientStop { position: 1; color: Theme.dark ? "#48484a" : "#8e8e93" } }
                        border.color: Qt.rgba(1, 1, 1, 0.25); border.width: 1
                        Text { anchors.centerIn: parent
                               text: Backend.userName.length > 0
                                     ? Backend.userName.charAt(0).toUpperCase() : "?"
                               color: win.onAccent
                               font.family: Theme.font; font.pixelSize: Theme.title2
                               font.weight: Font.DemiBold } }
                    Column { anchors.verticalCenter: parent.verticalCenter; spacing: 1
                             width: 132
                        Text { text: Backend.userName.length > 0
                                     ? Backend.userName
                                     : qsTr("Local account")
                               color: Theme.text
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font; font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold }
                        Text { visible: Backend.userName.length > 0
                               text: qsTr("Local account"); color: Theme.muted
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font; font.pixelSize: Theme.subhead } }
                }
                MouseArea { id: profileArea; anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.goPane("Users") } }
                Item { width: 1; height: 10 }
                Item { id: profileRow; width: parent.width; height: 48
                Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                    color: profileArea.pressed
                           ? Theme.sidebarSelectionHover
                           : profileArea.containsMouse ? Theme.hover
                                                     : "transparent"
                    border.width: profileRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } }
                activeFocusOnTab: true
                Keys.onSpacePressed: win.goPane("Users")
                Keys.onReturnPressed: win.goPane("Users")
                Keys.onEnterPressed: win.goPane("Users")
                Accessible.role: Accessible.Button
                Accessible.name: Backend.userName.length > 0
                    ? qsTr("%1, local account").arg(Backend.userName)
                    : qsTr("Local account")
                Accessible.onPressAction: win.goPane("Users")
                Row { spacing: 10; height: 48; leftPadding: 8
                    Rectangle { width: 36; height: 36; radius: 18
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0; color: Theme.dark ? "#636366" : "#aeaeb2" }
                            GradientStop { position: 1; color: Theme.dark ? "#48484a" : "#8e8e93" } }
                        border.color: Qt.rgba(1, 1, 1, 0.25); border.width: 1
                        Text { anchors.centerIn: parent
                               text: Backend.userName.length > 0
                                     ? Backend.userName.charAt(0).toUpperCase() : "?"
                               color: "white"
                               font.family: Theme.font; font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold } }
                    Column { anchors.verticalCenter: parent.verticalCenter; spacing: 1
                             width: 132
                        Text { text: Backend.userName; color: Theme.text
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font; font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold }
                        Text { text: qsTr("Local account"); color: Theme.muted
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font; font.pixelSize: Theme.subhead } }
                }
                GlassIcon { name: "chevron-right"; width: 13; height: 13
                            color: Theme.muted
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter }
                MouseArea { id: profileArea; anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.goPane("Users") } }
                Item { width: 1; height: 10 }
                // Software Update row (no fake badge: checks live in
                // General / Store, nothing claims an update exists).
                Rectangle { id: updateRow
                    width: parent.width; height: 44; radius: Theme.radiusRow
                    color: updateArea.pressed
                           ? Theme.sidebarSelectionHover
                           : updateArea.containsMouse ? Theme.hover
                                                      : "transparent"
                    border.width: updateRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: true
                    Keys.onSpacePressed: win.openUpdate()
                    Keys.onReturnPressed: win.openUpdate()
                    Keys.onEnterPressed: win.openUpdate()
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Software Update")
                    Accessible.onPressAction: win.openUpdate()
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    PaneIcon { pane: "General"
                               anchors.left: parent.left
                               anchors.leftMargin: Theme.sidebarPad
                               anchors.verticalCenter: parent.verticalCenter }
                    Column { anchors.left: parent.left
                             anchors.leftMargin: Theme.sidebarLabelX
                             anchors.right: parent.right
                             anchors.rightMargin: 30
                             anchors.verticalCenter: parent.verticalCenter
                             spacing: 1
                        Text { text: qsTr("Software Update"); color: Theme.text
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold }
                        Text { text: qsTr("Check for updates")
                               width: parent.width; elide: Text.ElideRight
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead } }
                    MouseArea { id: updateArea; anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.openUpdate() } }
                Item { width: 1; height: 6 }
                Repeater { model: Backend.paneGroups()
                    delegate: Column { id: grp
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 208; spacing: 2
                        Item { visible: grp.index > 0
                               width: 1; height: 7 }
                        Item { visible: grp.index > 0
                               width: 1; height: 7 }
                        Text { visible: grp.modelData.title.length > 0
                               text: grp.modelData.title
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold
                               leftPadding: 10
                               topPadding: grp.index > 0 ? 2 : 14
                               bottomPadding: 4 }
                        Repeater { model: grp.modelData.panes
                            delegate: Rectangle { id: item
                                required property string modelData
                                width: parent ? parent.width : 208
                                height: Theme.sidebarRow
                                radius: Theme.sidebarRowRadius
                                border.width: item.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                activeFocusOnTab: true
                                Keys.onSpacePressed: {
                                    win.goPane(item.modelData)
                                    search.text = "" }
                                Keys.onReturnPressed: {
                                    win.goPane(item.modelData)
                                    search.text = "" }
                                Keys.onEnterPressed: {
                                    win.goPane(item.modelData)
                                    search.text = "" }
                                color: area.pressed
                                       ? (win.pane === item.modelData
                                          && search.text.length === 0
                                          ? Qt.darker(Theme.accent, 1.18)
                                          : Theme.sidebarSelectionHover)
                                       : win.pane === item.modelData && search.text.length === 0
                                       ? Theme.accent
                                       : (area.containsMouse ? Theme.hover : "transparent")
                                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                PaneIcon { pane: item.modelData
                                           anchors.left: parent.left
                                           anchors.leftMargin: Theme.sidebarPad
                                           anchors.verticalCenter: parent.verticalCenter }
                                Text { anchors.left: parent.left
                                       anchors.leftMargin: Theme.sidebarLabelX
                                       anchors.right: parent.right
                                       anchors.rightMargin: 8
                                       elide: Text.ElideRight
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: win.displayName(item.modelData)
                                       color: win.pane === item.modelData && search.text.length === 0
                                              ? win.onAccent : Theme.text
                                       font.family: Theme.font; font.pixelSize: Theme.fontSize
                                       font.weight: win.pane === item.modelData
                                                    ? Font.DemiBold : Font.Normal }
                                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: { win.goPane(item.modelData); search.text = "" } }
                                Accessible.role: Accessible.ListItem
                                Accessible.name: win.displayName(item.modelData)
                                Accessible.selected:
                                    win.pane === item.modelData
                                Accessible.onPressAction: {
                                    win.goPane(item.modelData)
                                    search.text = "" } } } } } } } }
    Item { id: content; anchors.top: parent.top; anchors.bottom: parent.bottom
           anchors.left: sidebar.right; anchors.leftMargin: 8
           anchors.right: parent.right
        Row { visible: search.text.length === 0
              anchors.top: parent.top; anchors.topMargin: 14
              anchors.left: parent.left; anchors.leftMargin: Theme.formMargin
              spacing: 12
            GlassIconButton { icon: "chevron-left"; label: qsTr("Back")
                              visible: win.history.length > 0
                              anchors.verticalCenter: parent.verticalCenter
                              onClicked: win.goBack() }
            GlassIconButton { icon: "chevron-right"; label: qsTr("Forward")
                              visible: win.forwardStack.length > 0
                              anchors.verticalCenter: parent.verticalCenter
                              onClicked: win.goForward() }
            Text { text: win.displayName(win.pane); color: Theme.text
                   width: Math.min(implicitWidth, 420)
                   elide: Text.ElideRight
                   anchors.verticalCenter: parent.verticalCenter
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold } }
        // Search-to-row results replace the pane while searching.
        Flickable { id: resFlick; visible: search.text.length > 0
                    anchors.fill: parent; clip: true
                    contentHeight: resCol.implicitHeight + 40
                    // Tabbing results walked focus below the fold.
                    Connections { target: win
                        function onActiveFocusItemChanged() {
                            var item = win.activeFocusItem
                            if (!item || !resFlick.visible) return
                            for (var n = item; n; n = n.parent)
                                if (n === resCol) {
                                    var y = item.mapToItem(resCol, 0, 0).y
                                    if (y < resFlick.contentY)
                                        resFlick.contentY = Math.max(0, y - 8)
                                    else if (y + item.height
                                             > resFlick.contentY + resFlick.height)
                                        resFlick.contentY = y + item.height
                                                            - resFlick.height + 8
                                    return
                                }
                        } }
            Column { id: resCol; anchors.left: parent.left; anchors.right: parent.right
                     anchors.leftMargin: Theme.formMargin
                     anchors.rightMargin: Theme.formMargin
                     y: 24; spacing: 2
                GlassTitle { title: qsTr("Results for “%1”").arg(search.text)
                             size: Theme.title1 }
                Item { width: 1; height: 12 }
                Repeater { model: Backend.search(search.text)
                    delegate: Rectangle { id: hit
                        required property string modelData
                        width: parent ? parent.width : 520; height: 46
                        radius: Theme.radiusMedia
                        color: hitArea.pressed ? Theme.selection
                             : hitArea.containsMouse ? Theme.hover
                                                     : Theme.grouped
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.width: hit.activeFocus ? 1 : 0
                        border.color: Theme.focusRing
                        activeFocusOnTab: true
                        Keys.onSpacePressed: win.openResult(hit.modelData)
                        Keys.onReturnPressed: win.openResult(hit.modelData)
                        Keys.onEnterPressed: win.openResult(hit.modelData)
                        Accessible.role: Accessible.Button
                        Accessible.name: hit.modelData
                        Accessible.onPressAction:
                            win.openResult(hit.modelData)
                        PaneIcon { pane: hit.modelData.split(" › ")[0]
                                   anchors.left: parent.left
                                   anchors.leftMargin: Theme.sidebarPad
                                   anchors.verticalCenter: parent.verticalCenter }
                        Text { anchors.left: parent.left
                               anchors.leftMargin: Theme.sidebarLabelX
                               anchors.right: parent.right
                               anchors.rightMargin: 36
                               anchors.verticalCenter: parent.verticalCenter
                               elide: Text.ElideRight
                               text: hit.modelData; color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.fontSize }
                        GlassIcon { anchors.right: parent.right; anchors.rightMargin: 12
                               anchors.verticalCenter: parent.verticalCenter
                               name: "chevron-right"; width: 13; height: 13
                               color: Theme.muted }
                        MouseArea { id: hitArea; anchors.fill: parent; hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.openResult(hit.modelData) } } }
                EmptyState { visible: Backend.search(search.text).length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             icon: "search"; title: qsTr("No matches")
                             detail: qsTr("Try “awaz” for Sound, “roshni” for Brightness, or “glass” for Appearance.") } } }
        // Live panes: Team1* carry all 31 panes (774 rows), incl.
        // General with its real update check/apply section.
        // Real panes refresh their backend only when first shown.
        Item { anchors.top: parent.top; anchors.topMargin: 56
               anchors.bottom: parent.bottom
               anchors.left: parent.left; anchors.right: parent.right
            Team1ConnectPane { visible: search.text.length === 0
                                  && (win.pane === "Wi-Fi"
                                      || win.pane === "Bluetooth"
                                      || win.pane === "Network"
                                      || win.pane === "VPN"
                                      || win.pane === "Energy")
                         anchors.fill: parent; pane: win.pane }
            Team1PersonalPane { id: personalPane; visible: search.text.length === 0
                                  && (win.pane === "General"
                                      || win.pane === "Accessibility"
                                      || win.pane === "Appearance"
                                      || win.pane === "Menu Bar"
                                      || win.pane === "Desktop & Dock"
                                      || win.pane === "Displays"
                                      || win.pane === "Search"
                                      || win.pane === "Wallpaper"
                                      || win.pane === "Notifications")
                         anchors.fill: parent; pane: win.pane }
            Team1SystemPane { visible: search.text.length === 0
                                  && (win.pane === "Sound"
                                      || win.pane === "Focus"
                                      || win.pane === "Screen Time"
                                      || win.pane === "Lock Screen"
                                      || win.pane === "Family"
                                      || win.pane === "Users"
                                      || win.pane === "Privacy"
                                      || win.pane === "Security")
                         anchors.fill: parent; pane: win.pane }
            Team1InputPane { visible: search.text.length === 0
                                  && (win.pane === "Internet Accounts"
                                      || win.pane === "Passwords & Keys"
                                      || win.pane === "Apps"
                                      || win.pane === "Devices"
                                      || win.pane === "Keyboard"
                                      || win.pane === "Trackpad"
                                      || win.pane === "Mouse"
                                      || win.pane === "Printers & Scanners"
                                      || win.pane === "Advanced")
                         anchors.fill: parent; pane: win.pane } }
        GlassIconButton { icon: "help"; label: qsTr("Help")
                          anchors.right: parent.right
                          anchors.rightMargin: 16
                          anchors.bottom: parent.bottom
                          anchors.bottomMargin: 14; z: 5
                          onClicked: Backend.openHelp() } }
}
