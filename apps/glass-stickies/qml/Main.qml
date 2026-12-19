pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassStickies
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Stickies")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string selectedId: ""
    appId: "org.glassos.stickies"; appName: qsTr("Stickies")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Sticky"), action: "app:new" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Stickies"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "new")
            win.selectedId = Stickies.createSticky() }
    GlassContextMenu { id: stickyMenu
        model: [{ label: qsTr("Change Colour"), id: "colour" },
                { separator: true },
                { label: qsTr("Delete Sticky"), id: "delete",
                  danger: true }]
        onTriggered: (index, id) => {
            if (win.selectedId.length === 0) return
            if (id === "colour") Stickies.cycleColour(win.selectedId)
            else if (id === "delete") {
                Stickies.removeSticky(win.selectedId)
                win.selectedId = ""; editor.text = "" } } }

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
                text: qsTr("Stickies"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("＋ New sticky"); primary: true
                          onClicked: win.selectedId = Stickies.createSticky() } }
    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20; spacing: 12
        Item { width: 1; height: 4 }
        EmptyState { anchors.horizontalCenter: parent.horizontalCenter
                     visible: Stickies.stickies.length === 0
                     glyph: "▦"; title: qsTr("No stickies yet")
                     detail: qsTr("Create one — it is saved on this device as you type.") }
        Flickable { width: parent.width; height: parent.height - 210; clip: true
                    contentHeight: flow.height
            Flow { id: flow; width: parent.width; spacing: 14
                Repeater { model: Stickies.stickies
                    Rectangle { id: stickyCard; required property var modelData
                        width: 200; height: 170; radius: 6
                        color: modelData.colour
                        border.width: win.selectedId === modelData.id ? 3 : 0
                        border.color: Theme.accent
                        Text { anchors.fill: parent; anchors.margins: 12
                               wrapMode: Text.Wrap; clip: true; color: "#1c1c20"
                               font.family: Theme.font; font.pixelSize: 14
                               text: stickyCard.modelData.text.length > 0 ? stickyCard.modelData.text
                                                                : qsTr("(empty)") }
                        MouseArea { anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: mouse => {
                                win.selectedId = stickyCard.modelData.id
                                editor.text = stickyCard.modelData.text
                                if (mouse.button === Qt.RightButton) {
                                    const p = stickyCard.mapToItem(
                                                null, mouse.x, mouse.y)
                                    stickyMenu.openAt(p.x, p.y) } } } } } } }
        Rectangle { width: parent.width; height: 90; radius: 12
                    color: Theme.off; border.color: Theme.hairline; border.width: 1
            TextEdit { id: editor; anchors.fill: parent; anchors.margins: 12
                       color: Theme.text; font.family: Theme.font; font.pixelSize: 14
                       wrapMode: TextEdit.Wrap; clip: true
                       enabled: win.selectedId.length > 0
                       onTextChanged: if (win.selectedId.length > 0)
                           Stickies.updateText(win.selectedId, text) }
            Text { visible: editor.text.length === 0
                   anchors.top: parent.top; anchors.left: parent.left; anchors.margins: 12
                   text: win.selectedId.length > 0 ? qsTr("Type on the selected sticky…")
                                                    : qsTr("Select a sticky to edit it")
                   color: Theme.muted; font.family: Theme.font; font.pixelSize: 14 } }
        Row { spacing: 8
            GlassButton { label: qsTr("Change colour")
                          enabled: win.selectedId.length > 0
                          onClicked: Stickies.cycleColour(win.selectedId) }
            GlassButton { label: qsTr("Delete sticky")
                          enabled: win.selectedId.length > 0
                          onClicked: { Stickies.removeSticky(win.selectedId)
                                       win.selectedId = ""; editor.text = "" } }
            Text { text: Stickies.error; color: Theme.danger
                   font.family: Theme.font; font.pixelSize: 12
                   anchors.verticalCenter: parent.verticalCenter } } }

}
