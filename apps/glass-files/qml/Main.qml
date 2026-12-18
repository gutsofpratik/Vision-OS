import QtQuick
import QtQuick.Window
import GlassUI
import GlassFiles
// Finder-like Files: unified toolbar (back/forward, title, view
// switcher, sort, search), translucent sidebar, list/icons/columns/
// gallery, breadcrumb path bar + status, inspector, context menus,
// Quick Look, rename/new-folder sheets. macOS-first, no ribbon.
GlassWindow {
    id: win
    width: 1080; height: 680; visible: true; title: qsTr("Files")
    color: "transparent" // Liquid Glass body from GlassWindow
    property var selectedRows: []
    readonly property int selected: selectedRows.length > 0 ? selectedRows[0] : -1
    property bool inspectorOn: true
    property string errorText: ""
    property string noticeText: ""
    property var checksum: null
    function setSelection(rows) {
        selectedRows = rows
        fileList.selectedRows = rows
        iconView.selectedRows = rows
        gallery.selectedRows = rows
    }
    function selectedPaths() {
        let out = []
        for (let i = 0; i < selectedRows.length; ++i) {
            const m = Files.infoMap(selectedRows[i])
            if (m.path) out.push(m.path)
        }
        return out
    }
    function folderTitle() {
        if (Files.specialMode === "recents") return qsTr("Recents")
        if (Files.tagFilter.length > 0) return qsTr("Tag: %1").arg(Files.tagFilter)
        const parts = Files.path.split("/").filter(function(p) { return p.length > 0 })
        return parts.length > 0 ? parts[parts.length - 1] : qsTr("Computer")
    }
    Connections { target: Files as QtObject
        function onError(message) { win.errorText = message; errorTimer.restart() }
        function onNotice(message) { win.noticeText = message; noticeTimer.restart() }
        function onPathChanged() {
            win.setSelection([])
            if ((Files.tagFilter.length > 0 || Files.specialMode.length > 0)
                    && Files.viewMode === "columns")
                Files.viewMode = "list"
        } }
    Timer { id: errorTimer; interval: 6000; onTriggered: win.errorText = "" }
    Timer { id: noticeTimer; interval: 4000; onTriggered: win.noticeText = "" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
    }
    // Search pill: magnifier + capsule field (toolbar right, mac grammar).
    component SearchPill: Rectangle {
        id: pill
        property alias text: pillInput.text
        property string placeholder: qsTr("Search")
        implicitWidth: 200; implicitHeight: 32; radius: 16
        color: Theme.capsule
        border.color: pillInput.activeFocus ? Theme.accent : Theme.hairline
        border.width: 1
        GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            name: "search"; width: 14; height: 14; color: Theme.muted }
        TextInput { id: pillInput; anchors.fill: parent
            anchors.leftMargin: 30; anchors.rightMargin: 12
            verticalAlignment: TextInput.AlignVCenter; clip: true
            color: Theme.text; font.family: Theme.font
            font.pixelSize: Theme.fontSize }
        function focusInput() { pillInput.forceActiveFocus() }
        Text { visible: pillInput.text.length === 0
            anchors.left: parent.left; anchors.leftMargin: 30
            anchors.verticalCenter: parent.verticalCenter
            text: pill.placeholder; color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
    }
    // ---- Floating sidebar (8px inset, traffic lights inside it) ----
    Sidebar { id: sidebar
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.margins: 8
        width: 208 }
    TrafficLights { id: lights
        anchors.left: sidebar.left; anchors.leftMargin: 14
        anchors.top: sidebar.top; anchors.topMargin: 14
        onCloseClicked: win.close()
        onMinimiseClicked: win.showMinimized()
        onZoomClicked: win.toggleMaximised() }
    // ---- Toolbar: icon groups in glass capsules, no slab ----
    GlassToolbar {
        id: toolbar; anchors.top: parent.top; anchors.left: sidebar.right
        anchors.leftMargin: 8; anchors.right: parent.right
        height: Theme.toolbarHeight
        Row { anchors.left: parent.left; anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter; spacing: 12
            GlassGroup {
                GlassIconButton { icon: "chevron-left"; label: qsTr("Back")
                    enabled: Files.canGoBack; onClicked: Files.goBack() }
                GlassIconButton { icon: "chevron-right"; label: qsTr("Forward")
                    enabled: Files.canGoForward; onClicked: Files.goForward() } }
            Column { anchors.verticalCenter: parent.verticalCenter; spacing: 1
                Text { text: win.folderTitle(); color: Theme.text
                    font.family: Theme.font; font.pixelSize: Theme.title3
                    font.weight: Font.DemiBold }
                Text { text: qsTr("%1 items").arg(Files.count)
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead } } }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassGroup {
                GlassIconButton { icon: "grid"; label: qsTr("Icons")
                    selected: Files.viewMode === "icons"
                    onClicked: Files.viewMode = "icons" }
                GlassIconButton { icon: "list"; label: qsTr("List")
                    selected: Files.viewMode === "list"
                    onClicked: Files.viewMode = "list" }
                GlassIconButton { icon: "columns"; label: qsTr("Columns")
                    selected: Files.viewMode === "columns"
                    onClicked: { Files.clearTag(); Files.viewMode = "columns" } }
                GlassIconButton { icon: "gallery"; label: qsTr("Gallery")
                    selected: Files.viewMode === "gallery"
                    onClicked: Files.viewMode = "gallery" } }
            GlassGroup {
                GlassIconButton { icon: "plus"; label: qsTr("New Folder")
                    onClicked: newFolderSheet.open() }
                GlassIconButton { id: sortBtn; icon: "sort"; label: qsTr("Sort")
                    onClicked: { const p = sortBtn.mapToItem(null, 0, sortBtn.height)
                                 sortMenu.openAt(p.x, p.y + 6) } } }
            GlassGroup {
                GlassIconButton { icon: "share"; label: qsTr("Share")
                    enabled: win.selected >= 0
                    onClicked: Files.copyPaths(win.selectedPaths(), false) }
                GlassIconButton { icon: "info"; label: qsTr("Tags and Info")
                    selected: win.inspectorOn && win.selected >= 0
                    onClicked: win.inspectorOn = !win.inspectorOn }
                GlassIconButton { id: moreBtn; icon: "more"; label: qsTr("More")
                    onClicked: { const p = moreBtn.mapToItem(null, 0, moreBtn.height)
                                 bgMenu.openAt(p.x, p.y + 6) } } }
            SearchPill { id: searchField; width: 170
                onTextChanged: Files.filter = text } }
    }
