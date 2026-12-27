import QtQuick
import QtQuick.Window
import GlassUI
import GlassStickies
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Stickies")
    minimumWidth: 560; minimumHeight: 480
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Component.onCompleted: applyPrefs()
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }

    property string selectedId: ""
    function selectSticky(id, text, focusEditor) {
        win.selectedId = id
        editor.text = text
        if (focusEditor) editor.forceActiveFocus()
    }
    function createAndEdit() {
        win.selectedId = Stickies.createSticky()
        editor.text = ""
        editor.forceActiveFocus()
    }
    function deleteSelected() {
        if (win.selectedId.length === 0) return
        Stickies.removeSticky(win.selectedId)
        win.selectedId = ""; editor.text = ""
    }
    // A selected sticky that vanishes from the list (external edit,
    // another window, corrupt reload) must not leave a live editor
    // writing to an unknown id.
    Connections { target: Stickies
        function onChanged() {
            if (win.selectedId.length === 0) return
            for (var i = 0; i < Stickies.stickies.length; i++)
                if (Stickies.stickies[i].id === win.selectedId) return
            win.selectedId = ""; editor.text = ""
        } }
    appId: "org.glassos.stickies"; appName: qsTr("Stickies")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Sticky"), action: "app:new" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Redo"), action: "app:redo" },
            { label: qsTr("Cut"), action: "app:cut" },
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
        if (actionId === "new") win.createAndEdit() }
    GlassContextMenu { id: stickyMenu
        model: [{ label: qsTr("Change Colour"), id: "colour" },
                { separator: true },
                { label: qsTr("Delete Sticky"), id: "delete",
                  danger: true }]
        onTriggered: (index, id) => {
            if (win.selectedId.length === 0) return
            if (id === "colour") Stickies.cycleColour(win.selectedId)
            else if (id === "delete") win.deleteSelected() } }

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
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("＋ New sticky"); primary: true
                          onClicked: win.createAndEdit() } }
    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20; spacing: 12
        Item { width: 1; height: 4 }
        Item { width: parent.width
               height: Math.max(0, parent.height - 210)
            Flickable { id: cardFlick; anchors.fill: parent; clip: true
                        contentHeight: flow.height
                Flow { id: flow; width: parent.width; spacing: 14
                    Repeater { model: Stickies.stickies
                        Rectangle { id: stickyCard; required property var modelData
                            objectName: "stickyCard"
                            width: Math.min(200, flow.width); height: 170; radius: 6
                            color: modelData.colour
                            activeFocusOnTab: true
                            Accessible.role: Accessible.Button
                            Accessible.name: (modelData.text.length > 0
                                ? modelData.text : qsTr("(empty) sticky"))
                                + (win.selectedId === modelData.id
                                   ? qsTr(", selected") : "")
                            border.width: win.selectedId === modelData.id ? 3
                                        : stickyCard.activeFocus ? 2 : 0
                            border.color: Theme.accent
                            Keys.onPressed: event => {
                                if (event.key === Qt.Key_Return
                                        || event.key === Qt.Key_Enter
                                        || event.key === Qt.Key_Space) {
                                    win.selectSticky(stickyCard.modelData.id,
                                                     stickyCard.modelData.text, true)
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Left
                                        || event.key === Qt.Key_Right
                                        || event.key === Qt.Key_Up
                                        || event.key === Qt.Key_Down) {
                                    var list = Stickies.stickies, idx = -1
                                    for (var i = 0; i < list.length; i++)
                                        if (list[i].id === win.selectedId) idx = i
                                    if (idx < 0)
                                        for (var j = 0; j < list.length; j++)
                                            if (list[j].id === stickyCard.modelData.id) idx = j
                                    var step = (event.key === Qt.Key_Right
                                                || event.key === Qt.Key_Down) ? 1 : -1
                                    var next = Math.max(0, Math.min(list.length - 1, idx + step))
                                    if (list.length > 0)
                                        win.selectSticky(list[next].id, list[next].text, false)
                                    event.accepted = true
                                }
                            }
                            Text { anchors.fill: parent; anchors.margins: 12
                                   textFormat: Text.PlainText
                                   maximumLineCount: 8; elide: Text.ElideRight
                                   wrapMode: Text.Wrap; clip: true; color: "#1c1c20"
                                   font.family: Theme.font; font.pixelSize: 14
                                   text: stickyCard.modelData.text.length > 0 ? stickyCard.modelData.text
                                                                    : qsTr("(empty)") }
                            MouseArea { anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onClicked: mouse => {
                                    win.selectSticky(stickyCard.modelData.id,
                                                     stickyCard.modelData.text,
                                                     mouse.button === Qt.LeftButton)
                                    if (mouse.button === Qt.RightButton) {
                                        const p = stickyCard.mapToItem(
                                                    null, mouse.x, mouse.y)
                                        stickyMenu.openAt(p.x, p.y) } } } } } } }
            EmptyState { anchors.centerIn: parent
                         visible: Stickies.stickies.length === 0
                         glyph: "▦"; title: qsTr("No stickies yet")
                         detail: qsTr("Create one — it is saved on this device as you type.") } }
        Rectangle { width: parent.width; height: 90; radius: 12
                    color: Theme.off; border.color: Theme.hairline; border.width: 1
            Flickable { id: editorFlick; anchors.fill: parent; anchors.margins: 12
                        clip: true; contentWidth: width
                        contentHeight: editor.height
                TextEdit { id: editor; width: editorFlick.width
                           height: Math.max(contentHeight, editorFlick.height)
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 14
                           textFormat: TextEdit.PlainText
                           wrapMode: TextEdit.Wrap; clip: true
                           activeFocusOnTab: true
                           Accessible.role: Accessible.EditableText
                           Accessible.name: qsTr("Sticky text")
                           enabled: win.selectedId.length > 0
                           onCursorRectangleChanged: {
                               var r = cursorRectangle
                               if (r.y < editorFlick.contentY)
                                   editorFlick.contentY = r.y
                               else if (r.y + r.height > editorFlick.contentY + editorFlick.height)
                                   editorFlick.contentY = r.y + r.height - editorFlick.height
                           }
                           onTextChanged: if (win.selectedId.length > 0)
                               Stickies.updateText(win.selectedId, text) } }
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
                          onClicked: win.deleteSelected() }
            Text { text: Stickies.error; color: Theme.danger
                   width: Math.min(implicitWidth, 360)
                   wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                   font.family: Theme.font; font.pixelSize: 12
                   anchors.verticalCenter: parent.verticalCenter } } }

}
