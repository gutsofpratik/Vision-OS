pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassBooks
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Books")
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
    property string selectedPath: ""
    property string selectedTitle: ""
    property string body: ""
    function refresh() { win.shown = Books.search(win.query) }
    function openBook(b) {
        win.selectedPath = b.path; win.selectedTitle = b.title
        win.body = Books.readBook(b.path).text
    }
    Connections { target: Books; function onChanged() { win.refresh() } }
    appId: "org.glassos.books"; appName: qsTr("Books")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh Library"), action: "app:refresh" },
            { label: qsTr("Get Info"), action: "app:info" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Books"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") Books.refresh()
        else if (actionId === "info" && win.selectedPath.length > 0)
            infoSheet.open()
    }
    property var menuBook: null
    GlassContextMenu { id: bookMenu
        model: [{ label: qsTr("Open"), id: "open" },
                { label: qsTr("Get Info"), id: "info" }]
        onTriggered: (index, id) => {
            if (!win.menuBook) return
            win.openBook(win.menuBook)
            if (id === "info") infoSheet.open() } }
    GlassSheet { id: infoSheet; title: win.selectedTitle
        sheetWidth: 460; sheetHeight: 220
        Column { spacing: 8
            Text { width: 400; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: qsTr("Library folder: ") + Books.folder }
            Text { width: 400; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: win.selectedPath }
            GlassButton { label: qsTr("Done"); primary: true
                          onClicked: infoSheet.close() } } }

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
                text: qsTr("Books"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { width: 220; placeholder: qsTr("Search books")
                             onTextChanged: { win.query = text; win.refresh() } }
            GlassButton { label: qsTr("Refresh"); onClicked: Books.refresh() } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Flickable { width: 300; height: parent.height; clip: true
                    contentHeight: sideCol.height
            Column { id: sideCol; width: 300; spacing: 4
                Item { width: 1; height: 12 }
                EmptyState { width: 280; visible: win.shown.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             glyph: "▭"; title: qsTr("No books found")
                             detail: Books.error.length > 0 ? Books.error
                                 : qsTr("Add .txt or .md files to your Books folder.") }
                Repeater { model: win.shown
                    SidebarItem { required property var modelData
                        label: modelData.title + "  ·  " + modelData.format
                        selected: win.selectedPath === modelData.path
                        onClicked: win.openBook(modelData)
                        onRightClicked: (x, y) => {
                            win.menuBook = modelData
                            bookMenu.openAt(x, y) } } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 301; height: parent.height; spacing: 10
            Item { width: 1; height: 8 }
            Text { x: 16; width: parent.width - 32; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 15; font.bold: true
                   text: win.selectedTitle.length > 0 ? win.selectedTitle : qsTr("Pick a book") }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: qsTr("Library folder: ") + Books.folder
                       + qsTr(". Text and Markdown books open here; EPUB/PDF reading is not built yet.") }
            Flickable { x: 16; width: parent.width - 32; height: parent.height - 150
                        clip: true; contentHeight: readerText.height
                Text { id: readerText; width: parent.width; wrapMode: Text.Wrap
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 14; lineHeight: 1.35; text: win.body } } } }

}
