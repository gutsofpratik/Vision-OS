pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassWriter
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Writer")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    property string currentPath: ""
    property string savedText: ""
    property string status: qsTr("New document. Type a path like ~/Documents/note.md, then Open or Save.")
    property bool preview: false
    readonly property bool dirty: editor.text !== win.savedText
    readonly property int words: editor.text.trim().length === 0 ? 0
        : editor.text.trim().split(/\s+/).length
    function openPath(p) {
        var r = Writer.readFile(p)
        if (r.ok) {
            editor.text = r.text; win.savedText = r.text; win.currentPath = r.path
            pathField.text = r.path; win.status = qsTr("Opened ") + r.path
        } else win.status = r.error
    }
    function save() {
        var r = Writer.writeFile(pathField.text, editor.text)
        if (r.ok) {
            win.savedText = editor.text; win.currentPath = r.path
            pathField.text = r.path; win.status = qsTr("Saved ") + r.path
        } else win.status = r.error
    }
    function findNext() {
        var q = findField.text
        if (q.length === 0) return
        var hay = editor.text.toLowerCase(); var needle = q.toLowerCase()
        var idx = hay.indexOf(needle, editor.cursorPosition)
        if (idx < 0) idx = hay.indexOf(needle, 0)
        if (idx < 0) { win.status = qsTr("Not found: ") + q; return }
        editor.forceActiveFocus()
        editor.select(idx, idx + q.length)
        win.status = qsTr("Found at character ") + idx
    }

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
                text: qsTr("Writer") + (win.dirty ? " •" : ""); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("New")
                onClicked: { editor.text = ""; win.savedText = ""
                             win.currentPath = ""; pathField.text = ""
                             win.status = qsTr("New document.") } }
            GlassButton { label: win.preview ? qsTr("Edit") : qsTr("Preview")
                          onClicked: win.preview = !win.preview }
            GlassButton { label: qsTr("Save"); primary: true; onClicked: win.save() } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Column { width: 240; height: parent.height; spacing: 4
            Item { width: 1; height: 12 }
            Text { x: 12; text: qsTr("Recent"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize; font.bold: true }
            EmptyState { width: 220; visible: Writer.recent.length === 0
                         anchors.horizontalCenter: parent.horizontalCenter
                         glyph: "▭"; title: qsTr("Nothing recent")
                         detail: qsTr("Files you open or save appear here.") }
            Repeater { model: Writer.recent
                SidebarItem { required property string modelData
                    label: modelData; selected: win.currentPath === modelData
                    onClicked: win.openPath(modelData) } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 241; height: parent.height; spacing: 8
            Item { width: 1; height: 8 }
            Row { x: 16; width: parent.width - 32; spacing: 8
                GlassTextField { id: pathField; width: parent.width - 290
                                 placeholder: qsTr("~/Documents/note.md")
                                 onAccepted: win.openPath(text) }
                GlassButton { label: qsTr("Open"); onClicked: win.openPath(pathField.text) }
                GlassTextField { id: findField; width: 130; placeholder: qsTr("Find")
                                 onAccepted: win.findNext() }
                GlassButton { label: qsTr("Find"); onClicked: win.findNext() } }
            Flickable { id: flick; x: 16; width: parent.width - 32
                        height: parent.height - 140; clip: true
                        contentHeight: Math.max(editor.height, previewText.height)
                TextEdit { id: editor; visible: !win.preview
                           width: flick.width; height: Math.max(implicitHeight, flick.height)
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 14
                           wrapMode: TextEdit.Wrap; selectByMouse: true
                           selectionColor: Theme.selection
                           onCursorRectangleChanged: {
                               if (cursorRectangle.y + cursorRectangle.height > flick.contentY + flick.height)
                                   flick.contentY = cursorRectangle.y + cursorRectangle.height - flick.height
                               else if (cursorRectangle.y < flick.contentY)
                                   flick.contentY = cursorRectangle.y
                           } }
                Text { id: previewText; visible: win.preview; width: flick.width
                       wrapMode: Text.Wrap; color: Theme.text
                       font.family: Theme.font; font.pixelSize: 14; lineHeight: 1.35
                       textFormat: Text.MarkdownText; text: editor.text } }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: win.words + qsTr(" words · ") + editor.text.length
                       + qsTr(" characters · ") + win.status
                       + qsTr(" Plain/Markdown source; Preview renders Markdown. No rich-text formatting yet.") } } }
}
