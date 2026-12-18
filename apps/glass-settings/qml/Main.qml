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
    width: 940; height: 660; minimumWidth: 860; minimumHeight: 560; visible: true; title: qsTr("Settings")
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
    property string pane: Backend.initialPane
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
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
    }
    function openResult(label) {
        win.goPane(label.split(" › ")[0])
        search.text = ""
    }
    // Floating sidebar (8px inset); traffic lights live inside it.
    GlassSidebar { id: sidebar
                 anchors.top: parent.top; anchors.bottom: parent.bottom
                 anchors.left: parent.left; anchors.margins: 8
                 width: 242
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
                     anchors.leftMargin: 8; anchors.rightMargin: 8
                     y: 46; spacing: 1
                Item { width: parent.width; height: 48
                Rectangle { anchors.fill: parent; radius: 10
                    color: profileArea.containsMouse ? Theme.hover
                                                     : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } }
                Row { spacing: 10; height: 48; leftPadding: 8
                    Rectangle { width: 40; height: 40; radius: 20
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0; color: Qt.lighter(Theme.accent, 1.35) }
                            GradientStop { position: 1; color: Theme.accent } }
                        border.color: Qt.rgba(1, 1, 1, 0.25); border.width: 1
                        Text { anchors.centerIn: parent
                               text: Backend.userName.length > 0
                                     ? Backend.userName.charAt(0).toUpperCase() : "?"
                               color: "white"
                               font.family: Theme.font; font.pixelSize: Theme.title2
                               font.weight: Font.DemiBold } }
                    Column { anchors.verticalCenter: parent.verticalCenter; spacing: 1
                        Text { text: Backend.userName; color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold }
                        Text { text: qsTr("Glass account"); color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.subhead } }
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted
                                anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: profileArea; anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.goPane("Users") } }
                Item { width: 1; height: 8 }
                Rectangle { id: search; width: parent.width
                                 height: 30; radius: 15; color: Theme.capsule
                                 border.width: 1
                                 border.color: searchInput.activeFocus
                                               ? Theme.accent : Theme.hairline
                                 Behavior on border.color {
                                     ColorAnimation {
                                         duration: Theme.fadeMs } }
                                 property alias text: searchInput.text
                    GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"; width: 14; height: 14; color: Theme.muted }
                    TextInput { id: searchInput; anchors.fill: parent
                        anchors.leftMargin: 30; anchors.rightMargin: 12
