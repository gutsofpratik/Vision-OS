import QtQuick
import QtQuick.Window
import GlassUI
import GlassHelp
// Delegate rowItem.index/modelData are Repeater-required props;
// the linter cannot qualify them without Bound (GlassWindow trap).
// qmllint disable unqualified
// Vision Help handbook (testing544 F1-F8, frontend batch547):
// search reconciles selection, live Prefs reach the open window,
// sidebar/search shrink at minimum size, real search field with
// Return/Down/Esc + Find, right-click selects its row, material
// law (content pure, sidebar heavily-frosted flush pane), AT
// names + selectable body + scrollbars, PlainText + index-keyed
// selection + sanitised topics. mac Help grammar, nothing invented.
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Vision Help")
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    sidebarPaneWidth: Math.round(win.sideWidth)
    readonly property real sideWidth: win.width >= 700 ? 300
        : Math.max(72, Math.min(300, win.width * 0.38))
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
    property string selectedTitle: ""
    property string body: ""
    function selectTopic(index) {
        if (index < 0 || index >= win.shown.length) {
            win.selectedIndex = -1; win.selectedTitle = ""; win.body = ""
            return
        }
        win.selectedIndex = index
        win.selectedTitle = win.shown[index].title
        win.body = win.shown[index].body
    }
    function refresh() {
        var raw = Help.search(win.query) || []
        var clean = new Array(0)
        for (var i = 0; i < raw.length; ++i) {
            var t = raw[i] && raw[i].title != null ? String(raw[i].title) : ""
            if (t.trim().length === 0) continue
            clean.push({ title: t,
                         body: raw[i].body == null ? "" : String(raw[i].body) })
        }
        var prevTitle = win.selectedTitle, prevBody = win.body
        var hadSelection = win.selectedIndex >= 0
        win.shown = clean
        var keep = -1
        if (hadSelection)
            for (var j = 0; j < clean.length; ++j)
                if (clean[j].title === prevTitle
                        && clean[j].body === prevBody) { keep = j; break }
        if (keep >= 0) win.selectTopic(keep)
        else if (hadSelection && clean.length > 0) win.selectTopic(0)
        else if (hadSelection) win.selectTopic(-1)
        if (win.menuTopic
                && !(win.menuTopic.title === win.selectedTitle
                     && win.menuTopic.body === win.body))
            win.menuTopic = null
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
        win.selectTopic(0); win.focusRow(0)
    }
    appId: "org.glassos.help"; appName: qsTr("Vision Help")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Find…"), action: "app:find" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Vision Help"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "find") searchField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+F"
               onActivated: searchField.forceActiveFocus() }
    property var menuTopic: null
    GlassContextMenu { id: topicMenu
        model: [{ label: qsTr("Open Topic"), id: "open" }]
        onTriggered: (index, id) => {
            if (!win.menuTopic) return
            var at = win.shown.indexOf(win.menuTopic)
            if (at >= 0) win.selectTopic(at) } }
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
                text: qsTr("Vision Help"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        GlassTextField { id: searchField
                anchors.right: parent.right; anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                width: win.searchWidth; search: true; clearButton: true
                placeholder: qsTr("Search the handbook")
                onTextChanged: { win.query = text; win.refresh() }
                onAccepted: win.openFirstResult()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Down) {
                        win.openFirstResult(); event.accepted = true
                    } else if (event.key === Qt.Key_Escape
                               && searchField.text.length > 0) {
                        searchField.text = ""; event.accepted = true } } } }
    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Rectangle { width: win.sideWidth; height: parent.height
                    color: Theme.sidebarGlass
            Flickable { id: sideFlick; anchors.fill: parent; clip: true
                        contentHeight: sideCol.height; contentWidth: width
                Column { id: sideCol; x: 10
                         width: Math.max(0, win.sideWidth - 20); spacing: 4
                    Item { width: 1; height: 12 }
                    EmptyState { width: Math.max(0, win.sideWidth - 20)
                                 visible: win.shown.length === 0
                                 glyph: "?"; title: qsTr("No topics match")
                                 detail: qsTr("Try a different word.")
                                 Accessible.role: Accessible.StaticText
                                 Accessible.name: visible
                                     ? qsTr("No topics match. Try a different word.")
                                     : "" }
                    Repeater { model: win.shown
                        SidebarItem { id: rowItem; required property var modelData
                            required property int index
                            label: modelData.title
                            selected: win.selectedIndex === rowItem.index
                            onClicked: win.selectTopic(rowItem.index)
                            onRightClicked: (x, y) => {
                                win.selectTopic(rowItem.index)
                                win.menuTopic = modelData
                                topicMenu.openAt(x, y) } } } } }
            GlassScrollBar { target: sideFlick
                anchors.right: parent.right
                anchors.top: parent.top; anchors.bottom: parent.bottom } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Rectangle { width: Math.max(0, parent.width - win.sideWidth - 1)
                    height: parent.height; color: Theme.contentSurface
            Column { anchors.fill: parent; spacing: 10
                Item { width: 1; height: 8 }
                Text { id: titleText; objectName: "helpTitle"; x: 16
                       width: Math.max(0, parent.width - 32)
                       color: Theme.text; elide: Text.ElideRight
                       textFormat: Text.PlainText
                       font.family: Theme.font; font.pixelSize: 18
                       font.bold: true
                       text: win.selectedTitle.length > 0
                           ? win.selectedTitle : qsTr("Vision Help")
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text }
                Flickable { id: bodyFlick; x: 16
                            width: Math.max(0, parent.width - 32)
                            height: Math.max(0, parent.height - 90)
                            clip: true; contentHeight: bodyText.height
                            contentWidth: width; activeFocusOnTab: true
                            // Drag selects text (mac Help); wheel/Page keys scroll.
                            interactive: false
                            Keys.onPressed: event => {
                                var page = bodyFlick.height * 0.9
                                if (event.key === Qt.Key_PageDown)
                                    bodyFlick.contentY = Math.min(
                                        Math.max(0, bodyFlick.contentHeight
                                                 - bodyFlick.height),
                                        bodyFlick.contentY + page)
                                else if (event.key === Qt.Key_PageUp)
                                    bodyFlick.contentY = Math.max(0,
                                        bodyFlick.contentY - page)
                                else return
                                event.accepted = true }
                    TextEdit { id: bodyText; objectName: "helpBody"; width: parent.width
                           readOnly: true; selectByMouse: true
                           activeFocusOnTab: false
                           wrapMode: TextEdit.Wrap
                           textFormat: TextEdit.PlainText
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 14
                           selectionColor: Theme.selection
                           selectedTextColor: Theme.text
                           text: win.body.length > 0 ? win.body
                               : qsTr("Pick a topic. This handbook works offline and describes Vision as it actually is today, including unfinished parts.")
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text } } }
            GlassScrollBar { target: bodyFlick
                anchors.right: parent.right
                anchors.top: parent.top; anchors.bottom: parent.bottom } } }
}
