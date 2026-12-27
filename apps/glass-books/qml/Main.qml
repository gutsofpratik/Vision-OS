import QtQuick
import QtQuick.Window
import GlassUI
import GlassBooks
// Security batch831: book body/title/path/error are plain text,
// never AutoText markup (a .txt book is verbatim file content).
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Books")
    minimumWidth: 760; minimumHeight: 480
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    sidebarPaneWidth: win.sideWidth
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Component.onCompleted: { win.applyPrefs(); win.refresh() }
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    readonly property int sideWidth: win.width >= 760 ? 300
        : Math.max(72, Math.min(300, Math.round(win.width * 0.38)))
    readonly property int searchWidth: Math.max(60,
        Math.min(220, win.width - 320))
    property string query: ""
    property var shown: []
    property string selectedPath: ""
    property string selectedTitle: ""
    property string openPath: ""
    property string openTitle: ""
    property string body: ""
    property string notice: ""
    function _inShown(path) {
        for (var i = 0; i < win.shown.length; i++)
            if (win.shown[i].path === path) return true
        return false
    }
    function refresh() {
        win.shown = Books.search(win.query)
        if (win.selectedPath.length > 0 && !win._inShown(win.selectedPath)) {
            win.selectedPath = ""; win.selectedTitle = ""
        }
        if (win.openPath.length > 0 && !win._inShown(win.openPath)) {
            win.openPath = ""; win.openTitle = ""
            win.body = ""; win.notice = ""
        }
    }
    function selectBook(b) {
        win.selectedPath = b.path; win.selectedTitle = b.title
    }
    function openBook(b) {
        win.selectBook(b)
        win.openPath = b.path; win.openTitle = b.title
        var r = Books.readBook(b.path)
        if (r.ok) { win.body = r.text; win.notice = "" }
        else { win.body = ""; win.notice = r.text }
    }
    function bookAt(path) {
        for (var i = 0; i < win.shown.length; i++)
            if (win.shown[i].path === path) return win.shown[i]
        return null
    }
    function isDuplicate(b) {
        var n = 0
        for (var i = 0; i < win.shown.length; i++)
            if (win.shown[i].title === b.title) n++
        return n > 1
    }
    function rowLabel(b) {
        var s = b.title + "  ·  " + b.format
        if (b.readable === false) s += qsTr(" · not readable yet")
        if (win.isDuplicate(b)) {
            var parts = String(b.path).split("/")
            var folder = parts.length > 1 ? parts[parts.length - 2] : ""
            s += "  ·  " + folder + " · " + b.sizeKb + " KB"
        }
        return s
    }
    Connections { target: Books; function onChanged() { win.refresh() } }
    Shortcut { sequence: "Ctrl+F"
               onActivated: searchField.forceActiveFocus() }
    appId: "org.glassos.books"; appName: qsTr("Books")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh Library"), action: "app:refresh" },
            { label: qsTr("Get Info"), action: "app:info" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Find…"), action: "app:find" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Books"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") Books.refresh()
        else if (actionId === "find") searchField.forceActiveFocus()
        else if (actionId === "info") {
            var b = win.bookAt(win.selectedPath)
            if (b) { win.infoBook = b; infoSheet.open() }
        }
    }
    property var menuBook: null
    property var infoBook: null
    GlassContextMenu { id: bookMenu
        model: [{ label: qsTr("Open"), id: "open" },
                { label: qsTr("Get Info"), id: "info" }]
        onTriggered: (index, id) => {
            if (!win.menuBook) return
            if (id === "info") {
                win.infoBook = win.menuBook; infoSheet.open()
            } else win.openBook(win.menuBook) } }
    GlassSheet { id: infoSheet
        title: win.infoBook ? win.infoBook.title : ""
        sheetWidth: 460; sheetHeight: 220
        Column { spacing: 8
            Text { width: 400; wrapMode: Text.Wrap; color: Theme.muted
                   textFormat: Text.PlainText
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: qsTr("Library folder: ") + Books.folder }
            Text { width: 400; wrapMode: Text.Wrap; color: Theme.muted
                   textFormat: Text.PlainText
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: win.infoBook ? win.infoBook.path : "" }
            Text { width: 400; wrapMode: Text.Wrap; color: Theme.muted
                   textFormat: Text.PlainText
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: win.infoBook
                       ? win.infoBook.format + " · " + win.infoBook.sizeKb
                         + " KB" + (win.infoBook.readable === false
                             ? qsTr(" · not readable yet") : "")
                       : "" }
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
        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 104
                anchors.verticalCenter: parent.verticalCenter
                visible: win.width >= 560
                width: Math.max(0, win.width - win.searchWidth - 260)
                elide: Text.ElideRight
                text: qsTr("Books"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: searchField; width: win.searchWidth
                             search: true; clearButton: true
                             placeholder: qsTr("Search books")
                             onTextChanged: { win.query = text; win.refresh() }
                             onAccepted: {
                                 if (win.shown.length > 0)
                                     win.openBook(win.shown[0]) }
                             Keys.onEscapePressed: searchField.text = "" }
            GlassButton { label: qsTr("Refresh"); onClicked: Books.refresh() } }
    }
    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Rectangle { width: win.sideWidth; height: parent.height
                    color: Theme.sidebarGlass
            Flickable { id: sideFlick; anchors.fill: parent; clip: true
                        contentHeight: sideCol.height
                Column { id: sideCol; width: win.sideWidth; spacing: 4
                    Item { width: 1; height: 12 }
                    EmptyState { width: Math.max(0, win.sideWidth - 20)
                                 visible: win.shown.length === 0
                                 anchors.horizontalCenter: parent.horizontalCenter
                                 glyph: "▭"; title: qsTr("No books found")
                                 detail: Books.error.length > 0 ? Books.error
                                     : win.query.trim().length > 0
                                       ? qsTr("No results for '") + win.query + "'"
                                       : qsTr("Add .txt or .md files to your Books folder.") }
                    Repeater { model: win.shown
                        SidebarItem { required property var modelData
                            x: 10; width: Math.max(0, win.sideWidth - 20)
                            label: win.rowLabel(modelData)
                            opacity: modelData.readable === false ? 0.55 : 1
                            selected: win.selectedPath === modelData.path
                            onClicked: win.openBook(modelData)
                            onRightClicked: (x, y) => {
                                win.selectBook(modelData)
                                win.menuBook = modelData
                                bookMenu.openAt(x, y) } } } }
                GlassScrollBar { target: sideFlick; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: Math.max(0, parent.width - win.sideWidth - 1)
                 height: parent.height; spacing: 10
            Item { width: 1; height: 8 }
            Text { x: 16; width: Math.max(0, parent.width - 32)
                   color: Theme.text; elide: Text.ElideRight
                   textFormat: Text.PlainText
                   font.family: Theme.font; font.pixelSize: 15; font.bold: true
                   text: win.openTitle.length > 0 ? win.openTitle : qsTr("Pick a book")
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text }
            Text { x: 16; width: Math.max(0, parent.width - 32)
                   wrapMode: Text.Wrap; color: Theme.muted
                   textFormat: Text.PlainText
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: qsTr("Library folder: ") + Books.folder
                       + qsTr(". Text and Markdown books open here; EPUB/PDF reading is not built yet.") }
            Text { x: 16; width: Math.max(0, parent.width - 32)
                   visible: win.notice.length > 0
                   wrapMode: Text.Wrap; color: Theme.muted
                   textFormat: Text.PlainText
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: win.notice
                   Accessible.role: Accessible.StaticText
                   Accessible.name: win.notice }
            Flickable { id: readerFlick; x: 16
                        width: Math.max(0, parent.width - 32)
                        height: Math.max(0, parent.height - 150
                            - (win.notice.length > 0 ? 60 : 0))
                        clip: true; contentHeight: readerText.height
                Text { id: readerText; width: parent.width
                       wrapMode: Text.Wrap; textFormat: Text.PlainText
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 14; lineHeight: 1.35; text: win.body
                       Accessible.role: Accessible.StaticText
                       Accessible.name: win.openTitle.length > 0
                           ? qsTr("Book text: ") + win.openTitle
                           : qsTr("Book text") }
                GlassScrollBar { target: readerFlick; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom } } } }
}
