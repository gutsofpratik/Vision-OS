pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassCode
GlassWindow {
    id: win
    width: 1024; height: 680; visible: true; title: qsTr("Code")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.refreshInterp()
    }
    property string currentPath: ""
    property string savedText: ""
    property string language: "python"
    property string interp: ""
    property string output: ""
    property string status: qsTr("New buffer. Open a .py/.js file or type a path and Save.")
    readonly property bool dirty: editor.text !== win.savedText
    readonly property int lineCount: editor.text.split("\n").length
    function refreshInterp() { win.interp = Code.interpreterFor(win.language) }
    function setLanguage(lang) { win.language = lang; win.refreshInterp() }
    function openPath(p) {
        var r = Code.readFile(p)
        if (r.ok) {
            editor.text = r.text; win.savedText = r.text; win.currentPath = r.path
            pathField.text = r.path; win.status = qsTr("Opened ") + r.path
            if (r.path.endsWith(".js")) win.setLanguage("javascript")
            else if (r.path.endsWith(".py")) win.setLanguage("python")
        } else win.status = r.error
    }
    function save() {
        var r = Code.writeFile(pathField.text, editor.text)
        if (r.ok) {
            win.savedText = editor.text; win.currentPath = r.path
            pathField.text = r.path; win.status = qsTr("Saved ") + r.path
        } else win.status = r.error
    }
    function run() {
        win.status = qsTr("Running…")
        var r = Code.runBuffer(win.language, editor.text)
        win.output = r.output
        win.status = r.error.length > 0 ? r.error
            : qsTr("Finished, exit code ") + r.exitCode
    }
    function lineNumbers() {
        var s = ""
        for (var i = 1; i <= win.lineCount; ++i) s += i + "\n"
        return s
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
                text: qsTr("Code") + (win.dirty ? " •" : ""); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("Python"); primary: win.language === "python"
                          onClicked: win.setLanguage("python") }
            GlassButton { label: qsTr("JavaScript"); primary: win.language === "javascript"
                          onClicked: win.setLanguage("javascript") }
            GlassButton { label: qsTr("Save"); onClicked: win.save() }
            GlassButton { label: qsTr("Run"); primary: true; onClicked: win.run() } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Column { width: 220; height: parent.height; spacing: 4
            Item { width: 1; height: 12 }
            Text { x: 12; text: qsTr("Recent"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize; font.bold: true }
            EmptyState { width: 200; visible: Code.recent.length === 0
                         anchors.horizontalCenter: parent.horizontalCenter
                         glyph: "▭"; title: qsTr("Nothing recent")
                         detail: qsTr("Files you open or save appear here.") }
            Repeater { model: Code.recent
                SidebarItem { required property string modelData
                    label: modelData; selected: win.currentPath === modelData
                    onClicked: win.openPath(modelData) } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 221; height: parent.height; spacing: 8
            Item { width: 1; height: 8 }
            Row { x: 16; width: parent.width - 32; spacing: 8
                GlassTextField { id: pathField; width: parent.width - 140
                                 placeholder: qsTr("~/code/main.py")
                                 onAccepted: win.openPath(text) }
                GlassButton { label: qsTr("Open"); onClicked: win.openPath(pathField.text) } }
            Row { x: 16; width: parent.width - 32; height: parent.height - 280; spacing: 0
                Flickable { id: lineFlick; width: 48; height: parent.height
                            clip: true; interactive: false
                            contentHeight: lineText.height
                    Text { id: lineText; width: 40; horizontalAlignment: Text.AlignRight
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: 13; lineHeight: 1.35
                           text: win.lineNumbers() } }
                Flickable { id: flick; width: parent.width - 48; height: parent.height
                            clip: true; contentHeight: Math.max(editor.height, height)
                            contentWidth: Math.max(editor.width, width)
                            onContentYChanged: lineFlick.contentY = contentY
                    TextEdit { id: editor; width: Math.max(implicitWidth, flick.width)
                               height: Math.max(implicitHeight, flick.height)
                               color: Theme.text; font.family: Theme.monoFont
                               font.pixelSize: 13
                               wrapMode: TextEdit.NoWrap; selectByMouse: true
                               selectionColor: Theme.selection
                               Keys.onTabPressed: function(event) {
                                   editor.insert(editor.cursorPosition, "    ")
                                   event.accepted = true
                               }
                               onCursorRectangleChanged: {
                                   if (cursorRectangle.y + cursorRectangle.height > flick.contentY + flick.height)
                                       flick.contentY = cursorRectangle.y + cursorRectangle.height - flick.height
                                   else if (cursorRectangle.y < flick.contentY)
                                       flick.contentY = cursorRectangle.y
                               } } } }
            Text { x: 16; text: qsTr("Output"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize; font.bold: true }
            Flickable { x: 16; width: parent.width - 32; height: 110; clip: true
                        contentHeight: outText.height
                Text { id: outText; width: parent.width; wrapMode: Text.Wrap
                       color: Theme.text; font.family: Theme.monoFont; font.pixelSize: 12
                       text: win.output.length > 0 ? win.output
                           : qsTr("(no output yet — Run executes the current buffer)") } }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: win.status + qsTr(" · Interpreter: ")
                       + (win.interp.length > 0 ? win.interp
                           : qsTr("not found on PATH for ") + win.language)
                       + qsTr(" · 5s run timeout, no debugger or language server yet.") } } }
}
