pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassHelp
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Vision Help")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.refresh()
    }

    property string query: ""
    property var shown: []
    property string selectedTitle: ""
    property string body: ""
    function refresh() { win.shown = Help.search(win.query) }
    appId: "org.glassos.help"; appName: qsTr("Vision Help")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Vision Help"), action: "app:about" } ] } ]
    property var menuTopic: null
    GlassContextMenu { id: topicMenu
        model: [{ label: qsTr("Open Topic"), id: "open" }]
        onTriggered: (index, id) => {
            if (!win.menuTopic) return
            win.selectedTitle = win.menuTopic.title
            win.body = win.menuTopic.body } }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 104
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Vision Help"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { width: 220; placeholder: qsTr("Search the handbook")
                             onTextChanged: { win.query = text; win.refresh() } } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Flickable { width: 300; height: parent.height; clip: true
                    contentHeight: sideCol.height
            Column { id: sideCol; width: 300; spacing: 4
                Item { width: 1; height: 12 }
                EmptyState { width: 280; visible: win.shown.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             glyph: "?"; title: qsTr("No topics match")
                             detail: qsTr("Try a different word.") }
                Repeater { model: win.shown
                    SidebarItem { required property var modelData
                        label: modelData.title
                        selected: win.selectedTitle === modelData.title
                        onClicked: { win.selectedTitle = modelData.title
                                     win.body = modelData.body }
                        onRightClicked: (x, y) => {
                            win.menuTopic = modelData
                            topicMenu.openAt(x, y) } } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 301; height: parent.height; spacing: 10
            Item { width: 1; height: 8 }
            Text { x: 16; width: parent.width - 32; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 18; font.bold: true
                   text: win.selectedTitle.length > 0 ? win.selectedTitle
                                                       : qsTr("Vision Help") }
            Flickable { x: 16; width: parent.width - 32; height: parent.height - 90
                        clip: true; contentHeight: bodyText.height
                Text { id: bodyText; width: parent.width; wrapMode: Text.Wrap
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 14; lineHeight: 1.4
                       text: win.body.length > 0 ? win.body
                           : qsTr("Pick a topic. This handbook works offline and describes Vision as it actually is today, including unfinished parts.") } } } }

}
