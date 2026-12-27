import QtQuick
import QtQuick.Window
import GlassUI
import GlassDictionary
// Delegate rowItem.index/modelData are Repeater-required props;
// the linter cannot qualify them without Bound (GlassWindow trap).
// qmllint disable unqualified
// Dictionary (testing549 F1-F9, frontend batch552): Add never
// silently eats a definition, duplicate own words are rejected
// with feedback, own words are deletable (menu + Delete key,
// confirmed), selection is by row index, search reconciles a
// stale selection, live Prefs reach the open window, material
// law (content pure, sidebar heavily-frosted flush pane),
// responsive sidebar/search, real search field with
// Return/Down/Esc + Find, PlainText + elide/wrap, AT names.
// macOS Dictionary grammar, nothing invented. Backend untouched:
// dedupe/delete ride the existing userWords ids + removeWord, so
// this stacks cleanly with READY batch363's backend normaliser.
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Dictionary")
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    sidebarPaneWidth: Math.round(win.sideWidth)
    readonly property real sideWidth: win.width >= 760 ? 360
        : Math.max(72, Math.min(360, win.width * 0.38))
    readonly property real searchWidth: Math.max(60,
        Math.min(220, win.width * 0.32))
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

    property string query: ""
    property var shown: []
    property int selectedIndex: -1
    property string selectedWord: ""
    property string selectedDef: ""
    property string selectedSource: ""
    property string localError: ""
    property var menuWord: null
    property int menuIndex: -1
    property string pendingDeleteId: ""
    property string pendingDeleteWord: ""

    function cleanRow(raw, fallbackSource) {
        if (!raw || raw.word == null) return null
        var word = String(raw.word)
        if (word.trim().length === 0) return null
        return { word: word,
                 definition: raw.definition == null
                     ? "" : String(raw.definition),
                 source: raw.source == null
                     ? fallbackSource : String(raw.source) }
    }
    function selectRow(index) {
        if (index < 0 || index >= win.shown.length) {
            win.selectedIndex = -1; win.selectedWord = ""
            win.selectedDef = ""; win.selectedSource = ""
            return
        }
        win.selectedIndex = index
        win.selectedWord = win.shown[index].word
        win.selectedDef = win.shown[index].definition
        win.selectedSource = win.shown[index].source
    }
    function refresh() {
        var raw
        if (win.query.trim().length === 0) {
            // First launch / cleared search: your own words, not a
            // blank sidebar (backend search("") is [] by design).
            raw = []
            var own = Dictionary.userWords || []
            for (var i = 0; i < own.length; ++i) {
                var r = win.cleanRow(own[i], qsTr("Your word"))
                if (r) { r.source = qsTr("Your word"); raw.push(r) }
            }
        } else {
            raw = []
            var found = Dictionary.search(win.query) || []
            for (var j = 0; j < found.length; ++j) {
                var c = win.cleanRow(found[j], "")
                if (c) raw.push(c)
            }
        }
        var hadSelection = win.selectedIndex >= 0
        var prevWord = win.selectedWord, prevDef = win.selectedDef
        var prevSource = win.selectedSource, prevIndex = win.selectedIndex
        win.shown = raw
        if (!hadSelection) return
        // Keep the same row when it survives (index first, so
        // duplicate words keep exactly one selected row), else
        // move to the first shown row, else clear — never leave a
        // stale word beside a list that no longer contains it.
        if (prevIndex < raw.length
                && raw[prevIndex].word === prevWord
                && raw[prevIndex].definition === prevDef
                && raw[prevIndex].source === prevSource) {
            win.selectRow(prevIndex); return
        }
        for (var k = 0; k < raw.length; ++k)
            if (raw[k].word === prevWord
                    && raw[k].definition === prevDef
                    && raw[k].source === prevSource) {
                win.selectRow(k); return
            }
        win.selectRow(raw.length > 0 ? 0 : -1)
    }
    Connections { target: Dictionary
                  function onChanged() { win.refresh() } }
    function ownWordId(word, definition) {
        var own = Dictionary.userWords || []
        var fallback = ""
        for (var i = 0; i < own.length; ++i) {
            if (!own[i] || own[i].word == null) continue
            if (String(own[i].word) !== word) continue
            if (String(own[i].definition == null
                       ? "" : own[i].definition) === definition)
                return own[i].id == null ? "" : String(own[i].id)
            if (fallback.length === 0 && own[i].id != null)
                fallback = String(own[i].id)
        }
        return fallback
    }
    function addOwnWord() {
        var word = fWord.text.trim()
        if (word.length === 0) {
            // Never clear the fields on a rejected add: the typed
            // definition is the user's work (testing549 F1, P1).
            win.localError = qsTr("Type a word first — your definition is kept.")
            fWord.forceActiveFocus()
            return
        }
        var own = Dictionary.userWords || []
        for (var i = 0; i < own.length; ++i) {
            if (own[i] && own[i].word != null
                    && String(own[i].word).toLowerCase()
                       === word.toLowerCase()) {
                win.localError = qsTr("“%1” is already in your words.").arg(word)
                return
            }
        }
        Dictionary.addWord(word, fDef.text)
        var stored = false
        own = Dictionary.userWords || []
        for (var j = 0; j < own.length; ++j)
            if (own[j] && String(own[j].word) === word) stored = true
        if (!stored) {
            win.localError = Dictionary.error.length > 0
                ? Dictionary.error
                : qsTr("The word could not be added — your text is kept.")
            return
        }
        win.localError = ""
        fWord.text = ""; fDef.text = ""
        // Show the new word: searching it is the confirmation.
        searchField.text = word
        win.refresh()
        for (var k = 0; k < win.shown.length; ++k)
            if (win.shown[k].word === word
                    && win.shown[k].source === qsTr("Your word")) {
                win.selectRow(k); break
            }
    }
    function askDelete(word, definition) {
        var id = win.ownWordId(word, definition)
        if (id.length === 0) {
            win.localError = qsTr("That word is not one of yours.")
            return
        }
        win.pendingDeleteId = id
        win.pendingDeleteWord = word
        deleteDialog.open()
    }
    function focusRow(index) {
        var seen = -1, kids = sideCol.children
        for (var i = 0; i < kids.length; ++i) {
            if (!kids[i].isSidebarItem) continue
            if (++seen === index) { kids[i].forceActiveFocus(); return }
        }
    }
    function openFirstResult() {
        if (win.shown.length === 0) return
        win.selectRow(0); win.focusRow(0)
    }
    appId: "org.glassos.dictionary"; appName: qsTr("Dictionary")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Find…"), action: "app:find" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Dictionary"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "find") searchField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+F"
               onActivated: searchField.forceActiveFocus() }
    GlassContextMenu { id: wordMenu
        model: win.menuWord && win.menuWord.source === qsTr("Your word")
            ? [{ label: qsTr("Look Up"), id: "lookup" },
               { label: qsTr("Use as My Word"), id: "mine" },
               { label: qsTr("Delete Word"), id: "delete" }]
            : [{ label: qsTr("Look Up"), id: "lookup" },
               { label: qsTr("Use as My Word"), id: "mine" }]
        onTriggered: (index, id) => {
            if (!win.menuWord) return
            if (win.menuIndex >= 0) win.selectRow(win.menuIndex)
            if (id === "mine") fWord.text = win.menuWord.word
            else if (id === "delete")
                win.askDelete(win.menuWord.word,
                              win.menuWord.definition) } }
    GlassDialog { id: deleteDialog; destructive: true
        title: qsTr("Delete “%1”?").arg(win.pendingDeleteWord)
        message: qsTr("Your word and its definition are removed. This cannot be undone.")
        confirmLabel: qsTr("Delete"); cancelLabel: qsTr("Cancel")
        onConfirmed: {
            if (win.pendingDeleteId.length === 0) return
            var wasSelected = win.selectedWord === win.pendingDeleteWord
                && win.selectedSource === qsTr("Your word")
            Dictionary.removeWord(win.pendingDeleteId)
            win.pendingDeleteId = ""; win.pendingDeleteWord = ""
            win.localError = ""
            if (wasSelected) win.selectRow(-1)
            win.refresh()
        } }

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
                anchors.right: searchField.left; anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                visible: win.width >= 560
                elide: Text.ElideRight; textFormat: Text.PlainText
                text: qsTr("Dictionary"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        GlassTextField { id: searchField; objectName: "dictSearch"
                anchors.right: parent.right; anchors.rightMargin: 54
                anchors.verticalCenter: parent.verticalCenter
                width: win.searchWidth; search: true; clearButton: true
                placeholder: qsTr("Look up a word")
                onTextChanged: { win.query = text; win.refresh() }
                onAccepted: win.openFirstResult()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Down) {
                        win.openFirstResult(); event.accepted = true
                    } else if (event.key === Qt.Key_Escape
                               && searchField.text.length > 0) {
                        searchField.text = ""; event.accepted = true } } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Rectangle { width: win.sideWidth; height: parent.height
                    color: Theme.sidebarGlass
            Flickable { id: sideFlick; anchors.fill: parent; clip: true
                        contentHeight: sideCol.height; contentWidth: width
                Column { id: sideCol; x: 10
                         width: Math.max(0, win.sideWidth - 20); spacing: 4
                    Item { width: 1; height: 12 }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           textFormat: Text.PlainText
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 12
                           text: Dictionary.wordlistCount > 0
                               ? qsTr("System wordlist: ") + Dictionary.wordlistCount
                                 + qsTr(" words (") + Dictionary.wordlistPath
                                 + qsTr("). It checks spelling — it has no definitions.")
                               : qsTr("No system wordlist is installed on this device, so lookup covers only words you add yourself. Nothing is faked.")
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text }
                    EmptyState { width: parent.width
                                 visible: win.shown.length === 0
                                 glyph: "Aa"
                                 title: win.query.trim().length > 0
                                     ? qsTr("No matches")
                                     : qsTr("No words yet")
                                 detail: win.query.trim().length > 0
                                     ? qsTr("Try a shorter prefix, or add the word yourself.")
                                     : qsTr("Search the wordlist, or add your own word with its definition.")
                                 Accessible.role: Accessible.StaticText
                                 Accessible.name: visible
                                     ? title + ". " + detail : "" }
                    Repeater { model: win.shown
                        SidebarItem { id: rowItem
                            required property var modelData
                            required property int index
                            label: modelData.word + "  ·  " + modelData.source
                            selected: win.selectedIndex === rowItem.index
                            onClicked: win.selectRow(rowItem.index)
                            onRightClicked: (x, y) => {
                                win.selectRow(rowItem.index)
                                win.menuWord = modelData
                                win.menuIndex = rowItem.index
                                wordMenu.openAt(x, y) }
                            Keys.onPressed: event => {
                                if ((event.key === Qt.Key_Delete
                                     || event.key === Qt.Key_Backspace)
                                        && modelData.source
                                           === qsTr("Your word")) {
                                    win.selectRow(rowItem.index)
                                    win.askDelete(modelData.word,
                                                  modelData.definition)
                                    event.accepted = true } } } } } }
            GlassScrollBar { target: sideFlick
                anchors.right: parent.right
                anchors.top: parent.top; anchors.bottom: parent.bottom } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Rectangle { width: Math.max(0, parent.width - win.sideWidth - 1)
                    height: parent.height; color: Theme.contentSurface
            Flickable { id: contentFlick; anchors.fill: parent; clip: true
                        contentHeight: contentCol.height
                        contentWidth: width
                Column { id: contentCol; width: contentFlick.width
                         spacing: 10
                    Item { width: 1; height: 8 }
                    Text { id: titleText; objectName: "dictTitle"; x: 16
                           width: Math.max(0, parent.width - 32)
                           color: Theme.text; elide: Text.ElideRight
                           textFormat: Text.PlainText
                           font.family: Theme.font; font.pixelSize: 22
                           font.bold: true
                           text: win.selectedWord.length > 0
                               ? win.selectedWord : qsTr("Dictionary")
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text }
                    Text { id: defText; objectName: "dictDef"; x: 16
                           width: Math.max(0, parent.width - 32)
                           wrapMode: Text.Wrap
                           textFormat: Text.PlainText
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 14
                           text: win.selectedWord.length === 0
                               ? qsTr("Type a prefix to search. Your own words can carry definitions; system-wordlist matches confirm spelling only.")
                               : (win.selectedDef.length > 0
                                   ? win.selectedDef
                                   : qsTr("Found in the system wordlist. No definition is available offline for this word."))
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text }
                    Item { width: 1; height: 16 }
                    Text { x: 16; width: Math.max(0, parent.width - 32)
                           elide: Text.ElideRight
                           textFormat: Text.PlainText
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 15; font.bold: true
                           text: qsTr("Add your own word") }
                    GlassTextField { id: fWord; objectName: "dictWord"; x: 16
                                     width: Math.max(0, parent.width - 32)
                                     placeholder: qsTr("Word")
                                     onAccepted: fDef.forceActiveFocus() }
                    GlassTextField { id: fDef; objectName: "dictDefField"; x: 16
                                     width: Math.max(0, parent.width - 32)
                                     placeholder: qsTr("Definition in your own words")
                                     onAccepted: win.addOwnWord() }
                    Row { x: 16; width: Math.max(0, parent.width - 32)
                          spacing: 8
                        GlassButton { id: addButton; objectName: "dictAdd"
                            label: qsTr("＋ Add word"); primary: true
                            enabled: fWord.text.trim().length > 0
                            onClicked: win.addOwnWord() }
                        Text { id: errorText; objectName: "dictError"
                               width: Math.max(0, parent.width
                                               - addButton.width - 8)
                               wrapMode: Text.Wrap
                               textFormat: Text.PlainText
                               text: win.localError.length > 0
                                   ? win.localError : Dictionary.error
                               color: Theme.danger
                               font.family: Theme.font; font.pixelSize: 12
                               anchors.verticalCenter: parent.verticalCenter
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text } }
                    Text { x: 16; width: Math.max(0, parent.width - 32)
                           elide: Text.ElideRight
                           textFormat: Text.PlainText
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 12
                           text: qsTr("Your words: ")
                               + Dictionary.userWords.length
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text } } }
            GlassScrollBar { target: contentFlick
                anchors.right: parent.right
                anchors.top: parent.top; anchors.bottom: parent.bottom } } }
}
