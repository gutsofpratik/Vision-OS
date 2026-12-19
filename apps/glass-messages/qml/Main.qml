pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassMessages
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Messages")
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
    property string selectedId: ""
    property string selectedName: ""
    property var msgs: []
    function refresh() {
        win.shown = Messages.search(win.query)
        win.msgs = win.selectedId.length > 0 ? Messages.messagesFor(win.selectedId) : []
    }
    function openConv(c) { win.selectedId = c.id; win.selectedName = c.name; win.refresh() }
    function send() {
        if (Messages.sendMessage(win.selectedId, composeField.text))
            composeField.text = ""
    }
    Connections { target: Messages; function onChanged() { win.refresh() } }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 84
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Messages"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { width: 220; placeholder: qsTr("Search conversations")
                             onTextChanged: { win.query = text; win.refresh() } } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Column { width: 300; height: parent.height; spacing: 6
            Item { width: 1; height: 8 }
            Row { x: 12; spacing: 8
                GlassTextField { id: newField; width: 190
                                 placeholder: qsTr("New conversation name")
                                 onAccepted: newBtn.clicked() }
                GlassButton { id: newBtn; label: qsTr("New")
                    onClicked: {
                        var id = Messages.createConversation(newField.text)
                        if (id.length > 0) {
                            win.selectedId = id; win.selectedName = newField.text.trim()
                            newField.text = ""; win.refresh()
                        }
                    } } }
            Flickable { width: 300; height: parent.height - 110; clip: true
                        contentHeight: sideCol.height
                Column { id: sideCol; width: 300; spacing: 4
                    EmptyState { width: 280; visible: win.shown.length === 0
                                 anchors.horizontalCenter: parent.horizontalCenter
                                 glyph: "○"; title: qsTr("No conversations")
                                 detail: Messages.error.length > 0 ? Messages.error
                                     : qsTr("Start a local conversation above. Nothing is seeded.") }
                    Repeater { model: win.shown
                        SidebarItem { required property var modelData
                            label: modelData.name + "  ·  " + modelData.count
                            selected: win.selectedId === modelData.id
                            onClicked: win.openConv(modelData) } } } }
            GlassButton { x: 12; label: qsTr("Delete conversation")
                          enabled: win.selectedId.length > 0
                          onClicked: { Messages.deleteConversation(win.selectedId)
                                       win.selectedId = ""; win.selectedName = "" } }
        }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 301; height: parent.height; spacing: 8
            Item { width: 1; height: 8 }
            Text { x: 16; width: parent.width - 32; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 15; font.bold: true
                   text: win.selectedName.length > 0 ? win.selectedName
                       : qsTr("Pick or start a conversation") }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: qsTr("Local only — no network delivery yet. Messages are stored on this device at ")
                       + Messages.storagePath }
            Flickable { id: msgFlick; x: 16; width: parent.width - 32
                        height: parent.height - 190; clip: true
                        contentHeight: msgCol.height
                        onContentHeightChanged: contentY = Math.max(0, contentHeight - height)
                Column { id: msgCol; width: msgFlick.width; spacing: 8
                    Repeater { model: win.msgs
                        Item { id: msgItem; required property var modelData
                               width: msgCol.width; height: bubble.height + 16
                            Rectangle { id: bubble; radius: 14; color: Theme.accent
                                        width: Math.min(440, msgCol.width * 0.8)
                                        height: bubbleText.height + 18
                                        anchors.right: parent.right
                                Text { id: bubbleText; x: 12; y: 9
                                       width: parent.width - 24; wrapMode: Text.Wrap
                                       color: "white"; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       text: msgItem.modelData.text } }
                            Text { anchors.right: parent.right; anchors.top: bubble.bottom
                                   anchors.topMargin: 2; color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: 11
                                   text: msgItem.modelData.ts + qsTr(" · local only") } } } } }
            Row { x: 16; width: parent.width - 32; spacing: 8
                GlassTextField { id: composeField; width: parent.width - 130
                                 placeholder: qsTr("Write a local message…")
                                 onAccepted: win.send() }
                GlassButton { label: qsTr("Send"); primary: true
                              enabled: win.selectedId.length > 0
                              onClicked: win.send() } }
        } }
}
