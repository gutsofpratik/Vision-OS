pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassDictionary
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Dictionary")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string query: ""
    property var shown: []
    property string selectedWord: ""
    property string selectedDef: ""
    function refresh() { win.shown = Dictionary.search(win.query) }
    Connections { target: Dictionary; function onChanged() { win.refresh() } }
    appId: "org.glassos.dictionary"; appName: qsTr("Dictionary")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Dictionary"), action: "app:about" } ] } ]
    property var menuWord: null
    GlassContextMenu { id: wordMenu
        model: [{ label: qsTr("Look Up"), id: "lookup" },
                { label: qsTr("Use as My Word"), id: "mine" }]
        onTriggered: (index, id) => {
            if (!win.menuWord) return
            win.selectedWord = win.menuWord.word
            win.selectedDef = win.menuWord.definition
            if (id === "mine") fWord.text = win.menuWord.word } }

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
                text: qsTr("Dictionary"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { width: 220; placeholder: qsTr("Look up a word")
                             onTextChanged: { win.query = text; win.refresh() } } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Flickable { width: 360; height: parent.height; clip: true
                    contentHeight: sideCol.height
            Column { id: sideCol; width: 360; spacing: 4
                Item { width: 1; height: 12 }
                Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 12
                       text: Dictionary.wordlistCount > 0
                           ? qsTr("System wordlist: ") + Dictionary.wordlistCount
                             + qsTr(" words (") + Dictionary.wordlistPath
                             + qsTr("). It checks spelling — it has no definitions.")
                           : qsTr("No system wordlist is installed on this device, so lookup covers only words you add yourself. Nothing is faked.") }
                EmptyState { width: 320; anchors.horizontalCenter: parent.horizontalCenter
                             visible: win.query.length > 0 && win.shown.length === 0
                             glyph: "Aa"; title: qsTr("No matches")
                             detail: qsTr("Try a shorter prefix, or add the word yourself.") }
                Repeater { model: win.shown
                    SidebarItem { required property var modelData
                        label: modelData.word + "  ·  " + modelData.source
                        selected: win.selectedWord === modelData.word
                        onClicked: { win.selectedWord = modelData.word
                                     win.selectedDef = modelData.definition }
                        onRightClicked: (x, y) => {
                            win.menuWord = modelData
                            wordMenu.openAt(x, y) } } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 361; height: parent.height; spacing: 10
            Item { width: 1; height: 8 }
            Text { x: 16; width: parent.width - 32; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 22; font.bold: true
                   text: win.selectedWord.length > 0 ? win.selectedWord
                                                      : qsTr("Dictionary") }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 14
                   text: win.selectedWord.length === 0
                       ? qsTr("Type a prefix to search. Your own words can carry definitions; system-wordlist matches confirm spelling only.")
                       : (win.selectedDef.length > 0 ? win.selectedDef
                           : qsTr("Found in the system wordlist. No definition is available offline for this word.")) }
            Item { width: 1; height: 16 }
            Text { x: 16; color: Theme.text; font.family: Theme.font
                   font.pixelSize: 15; font.bold: true; text: qsTr("Add your own word") }
            GlassTextField { id: fWord; x: 16; width: parent.width - 32
                             placeholder: qsTr("Word") }
            GlassTextField { id: fDef; x: 16; width: parent.width - 32
                             placeholder: qsTr("Definition in your own words") }
            Row { x: 16; spacing: 8
                GlassButton { label: qsTr("＋ Add word"); primary: true
                    onClicked: { Dictionary.addWord(fWord.text, fDef.text)
                                 fWord.text = ""; fDef.text = ""; win.refresh() } }
                Text { text: Dictionary.error; color: Theme.danger
                       font.family: Theme.font; font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter } }
            Text { x: 16; color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12
                   text: qsTr("Your words: ") + Dictionary.userWords.length } } }

}
