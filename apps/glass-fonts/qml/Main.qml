import QtQuick
import QtQuick.Window
import GlassUI
import GlassFonts
// Font Book — mac grammar: integrated frosted sidebar (own-typeface
// rows, count badges) flush against pure content, scrolling specimen
// preview. Material law: content Theme.contentSurface pure, sidebar
// GlassSidebar/sidebarGlass (Clear clear, Tinted dark charcoal),
// scroll-edge frost never black shadows. Install/remove not built.
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Font Book")
    minimumWidth: 680; minimumHeight: 460
    color: "transparent" // GlassWindow body paints the rounded content (batch1137: no duplicate GlassSurface over the sidebar cut-out)
    sidebarPaneWidth: win.sidebarOpen ? Theme.sidebarWidth : 0
    property bool sidebarOpen: true
    property string query: ""
    property var shown: []
    property string selected: ""
    property var menuFont: null
    property var menuAnchor: null
    property bool refreshing: false
    readonly property var selectedEntry: {
        for (var i = 0; i < win.shown.length; ++i)
            if (win.shown[i].family === win.selected) return win.shown[i]
        return null }
    readonly property bool hasSelection: win.selectedEntry !== null
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion }
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    Component.onCompleted: { win.applyPrefs(); win.refresh() }
    // F2/F3 selection always a visible family: auto-first on open,
    // move to first shown when filtered out/vanished, clear if none.
    function refresh() {
        win.shown = Fonts.search(win.query)
        if (!win.selectedEntry)
            win.selected = win.shown.length > 0 ? win.shown[0].family : ""
        win.ensureSelectedVisible() }
    Connections { target: Fonts; function onChanged() { win.refresh() } }
    // F13 frontend: busy paints before synchronous fc-list runs.
    function doRefresh() {
        if (win.refreshing) return
        win.refreshing = true
        Qt.callLater(function() { Fonts.refresh(); win.refreshing = false }) }
    function selectedIndex() {
        for (var i = 0; i < win.shown.length; ++i)
            if (win.shown[i].family === win.selected) return i
        return -1 }
    function ensureSelectedVisible() {
        var i = win.selectedIndex()
        if (i < 0 || !sideFlick) return
        var rowY = sideHeader.height + i * (Theme.sidebarRow + 2)
        var maxY = Math.max(0, sideFlick.contentHeight - sideFlick.height)
        if (rowY < sideFlick.contentY)
            sideFlick.contentY = Math.max(0, rowY - 8)
        else if (rowY + Theme.sidebarRow > sideFlick.contentY + sideFlick.height)
            sideFlick.contentY = Math.min(maxY,
                rowY + Theme.sidebarRow - sideFlick.height + 8) }
    function focusSelectedRow() {
        for (var i = 0; i < sideCol.children.length; ++i) {
            var c = sideCol.children[i]
            if (c.isFontRow && c.familyName === win.selected) {
                c.forceActiveFocus(); return } } }
    function selectFamily(family, focusRow) {
        win.selected = family; win.ensureSelectedVisible()
        if (focusRow) win.focusSelectedRow() }
    function moveSelection(dir) {
        if (win.shown.length === 0) return
        var i = win.selectedIndex()
        var n = dir === 0 ? 0 : dir === 2 ? win.shown.length - 1
              : Math.max(0, Math.min(win.shown.length - 1, i + dir))
        win.selectFamily(win.shown[n].family, true) }
    appId: "org.glassos.fonts"; appName: qsTr("Font Book")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh"), action: "app:refresh", shortcut: "Ctrl+R" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Redo"), action: "app:redo" }, { sep: true },
            { label: qsTr("Cut"), action: "app:cut" },
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Font Book"), action: "app:about" } ] } ]
    onMenuAction: actionId => { if (actionId === "refresh") win.doRefresh() }
    Shortcut { sequence: "Ctrl+F"; onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+R"; onActivated: win.doRefresh() }
    // F9 right-click selects; only applicable action kept (Preview
    // no-op removed, never faded), anchored to clicked row.
    GlassContextMenu { id: fontMenu
        model: [{ label: qsTr("Specimen Popover"), id: "specimen" }]
        onTriggered: (index, id) => {
            if (id === "specimen" && win.menuAnchor)
                specimenPop.openAt(win.menuAnchor) } }
    GlassPopover { id: specimenPop; panelWidth: 340
        panelHeight: specimenCol.implicitHeight + 24
        Column { id: specimenCol; spacing: 6; width: 308
            Text { width: parent.width; elide: Text.ElideRight
                   text: win.hasSelection ? win.selected : qsTr("No family selected")
                   color: Theme.text; font.family: Theme.font
                   textFormat: Text.PlainText
                   font.pixelSize: 15; font.bold: true
                   Accessible.role: Accessible.StaticText; Accessible.name: text }
            Text { width: parent.width; wrapMode: Text.Wrap; color: Theme.text
                   font.pixelSize: 30
                   font.family: win.hasSelection ? win.selected : Theme.font
                   text: qsTr("AaBbCc 0123") }
            Text { id: specimenPangram; width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.pixelSize: 14
                   font.family: win.hasSelection ? win.selected : Theme.font
                   text: qsTr("The quick brown fox jumps over the lazy dog") } } }
    GlassPanel { anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        GlassSidebarToggle { anchors.left: parent.left; anchors.leftMargin: 92
            anchors.verticalCenter: parent.verticalCenter
            sidebarOpen: win.sidebarOpen
            onToggled: win.sidebarOpen = !win.sidebarOpen }
        Text { anchors.left: parent.left; anchors.leftMargin: 132
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Font Book"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: searchField
                             width: Math.max(130, Math.min(220, win.width - 560))
                             search: true; clearButton: true
                             placeholder: qsTr("Search fonts")
                             Keys.onEscapePressed: event => {
                                 searchField.text = ""; event.accepted = true }
                             onTextChanged: { win.query = text; win.refresh() } }
            GlassButton { id: specimenBtn; label: qsTr("Specimen")
                          enabled: win.hasSelection
                          onClicked: specimenPop.openAt(specimenBtn) }
            GlassButton { id: refreshBtn
                          label: win.refreshing ? qsTr("Refreshing…") : qsTr("Refresh")
                          enabled: !win.refreshing
                          onClicked: win.doRefresh() } } }
    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Item { id: sidebarItem; clip: true; visible: width > 1
               enabled: win.sidebarOpen
               width: win.sidebarOpen ? Theme.sidebarWidth : 0
               height: parent.height
            GlassSidebar { width: Theme.sidebarWidth; height: parent.height
                           squareTop: true; scrollEdge: true
                Flickable { id: sideFlick; anchors.fill: parent; clip: true
                            contentHeight: sideCol.height + 16
                    Column { id: sideCol; width: Theme.sidebarWidth; spacing: 2
                        Item { id: sideHeader; width: parent.width; height: 34
                            GlassSidebarSection { anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                first: true
                                text: qsTr("Families · %1").arg(win.shown.length) } }
                        EmptyState { width: parent.width - 24; x: 12
                                     visible: win.shown.length === 0
                                     glyph: "F"; title: qsTr("No fonts listed")
                                     detail: Fonts.error.length > 0 ? Fonts.error
                                         : qsTr("No family matches your search.") }
                        Repeater { model: win.shown
                            Rectangle { id: row
                                required property var modelData
                                readonly property bool isFontRow: true
                                readonly property string familyName: modelData.family
                                readonly property bool isSelected:
                                    win.selected === modelData.family
                                x: 10; width: Theme.sidebarWidth - 20
                                height: Theme.sidebarRow
                                radius: Theme.sidebarRowRadius
                                color: row.isSelected ? Theme.accent
                                     : rowArea.containsMouse ? Theme.hover : "transparent"
                                activeFocusOnTab: row.isSelected
                                // Qt flips activeFocusOnTab on
                                // forceActiveFocus; rebind so the
                                // list stays one Tab stop (F7d).
                                onActiveFocusChanged:
                                    row.activeFocusOnTab = Qt.binding(
                                        function() { return row.isSelected })
                                Keys.onPressed: event => {
                                    Theme.noteKeyboard()
                                    if (event.key === Qt.Key_Up) win.moveSelection(-1)
                                    else if (event.key === Qt.Key_Down) win.moveSelection(1)
                                    else if (event.key === Qt.Key_Home) win.moveSelection(0)
                                    else if (event.key === Qt.Key_End) win.moveSelection(2)
                                    else if (event.key === Qt.Key_Return
                                             || event.key === Qt.Key_Enter)
                                        specimenPop.openAt(row)
                                    else return
                                    event.accepted = true }
                                Rectangle { anchors.fill: parent
                                    visible: row.activeFocus && Theme.keyboardNavigation
                                    radius: row.radius; color: "transparent"
                                    border.width: 2; border.color: Theme.focusRing }
                                Text { anchors.left: parent.left; anchors.leftMargin: 10
                                       anchors.right: badge.left; anchors.rightMargin: 8
                                       anchors.verticalCenter: parent.verticalCenter
                                       textFormat: Text.PlainText
                                       elide: Text.ElideRight; text: row.familyName
                                       font.family: row.familyName
                                       font.pixelSize: Theme.sidebarFontSize
                                       font.weight: row.isSelected ? Font.DemiBold : Font.Medium
                                       color: row.isSelected ? Theme.accentInk : Theme.text }
                                Text { id: badge; anchors.right: parent.right
                                       anchors.rightMargin: 10
                                       anchors.verticalCenter: parent.verticalCenter
                                       textFormat: Text.PlainText
                                       text: String(row.modelData.styles)
                                       font.family: Theme.font; font.pixelSize: Theme.subhead
                                       color: row.isSelected ? Theme.accentInk : Theme.muted }
                                MouseArea { id: rowArea; anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: mouse => {
                                        Theme.noteMouseFocus(); row.forceActiveFocus()
                                        win.selectFamily(row.familyName, false)
                                        if (mouse.button === Qt.RightButton) {
                                            win.menuFont = row.modelData
                                            win.menuAnchor = row
                                            var p = row.mapToItem(null, mouse.x, mouse.y)
                                            fontMenu.openAt(p.x, p.y) } }
                                    onDoubleClicked: mouse => {
                                        if (mouse.button === Qt.LeftButton) {
                                            win.selectFamily(row.familyName, false)
                                            specimenPop.openAt(row) } } }
                                Accessible.role: Accessible.ListItem
                                Accessible.name: qsTr("%1, %2 font files")
                                    .arg(row.familyName).arg(row.modelData.styles)
                                Accessible.selected: row.isSelected
                                Accessible.focusable: true
                                Accessible.onPressAction: win.selectFamily(row.familyName, true)
                            } } } }
                GlassScrollBar { target: sideFlick; anchors.right: parent.right
                                 anchors.top: parent.top; anchors.bottom: parent.bottom } } }
        Rectangle { id: contentPane
                    width: Math.max(0, parent.width - sidebarItem.width)
                    height: parent.height; color: Theme.contentSurface
            Flickable { id: previewFlick; anchors.fill: parent; clip: true
                        contentHeight: previewCol.height + 24
                Column { id: previewCol; width: contentPane.width; spacing: 12
                    Item { width: 1; height: 8 }
                    Text { id: heading; x: 16; width: parent.width - 32
                           textFormat: Text.PlainText
                           elide: Text.ElideRight; color: Theme.text
                           font.family: Theme.font; font.pixelSize: 15; font.bold: true
                           text: win.hasSelection ? win.selected : qsTr("Pick a font family")
                           Accessible.role: Accessible.StaticText
                           Accessible.name: win.hasSelection
                               ? qsTr("%1, %2 font files").arg(win.selected)
                                     .arg(win.selectedEntry.styles) : text }
                    Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font; font.pixelSize: 12
                           text: qsTr("Families installed on this device, from fontconfig. The number is how many font files report that family. Installing or removing fonts is not built yet.") }
                    GlassTextField { id: previewField; x: 16; width: parent.width - 32
                                     enabled: win.hasSelection
                                     placeholder: qsTr("Preview text") }
                    Repeater { model: win.hasSelection ? [13, 18, 24, 36, 54] : []
                        Row { required property int modelData
                              x: 16; width: parent.width - 32; spacing: 10
                            Text { width: 36; color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: 11
                                   text: qsTr("%1 pt").arg(parent.modelData) }
                            Text { width: parent.width - 46; wrapMode: Text.Wrap
                                   textFormat: Text.PlainText
                                   color: Theme.text; font.pixelSize: parent.modelData
                                   font.family: win.selected
                                   text: previewField.text.length > 0 ? previewField.text
                                       : qsTr("The quick brown fox jumps over the lazy dog 0123456789")
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: qsTr("%1 point preview in %2: %3")
                                       .arg(parent.modelData).arg(win.selected).arg(text) } } } } }
            GlassScrollEdge { anchors.top: parent.top; anchors.left: parent.left
                              anchors.right: parent.right; edge: "top"
                              strength: Math.max(0, Math.min(1, previewFlick.contentY / 28))
                              active: strength > 0.02 }
            GlassScrollEdge { anchors.bottom: parent.bottom; anchors.left: parent.left
                              anchors.right: parent.right; edge: "bottom"
                              strength: Math.max(0, Math.min(1, (previewFlick.contentHeight - previewFlick.height - previewFlick.contentY) / 28))
                              active: strength > 0.02 }
            GlassScrollBar { target: previewFlick; anchors.right: parent.right
                             anchors.top: parent.top; anchors.bottom: parent.bottom } } }
}
