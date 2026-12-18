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
    FileList { id: fileList; visible: Files.viewMode === "list"
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        anchors.top: toolbar.bottom; anchors.bottom: pathBar.top
        anchors.bottomMargin: 6
        anchors.left: sidebar.right; anchors.leftMargin: 8
        anchors.right: info.visible ? info.left : parent.right
        anchors.rightMargin: info.visible ? 8 : 8
        onSelectionChanged: rows => win.setSelection(rows)
        onContextRequested: (row, x, y) => fileMenu.openAt(x, y)
        onBackgroundContext: (x, y) => bgMenu.openAt(x, y)
        onNewFolderRequested: newFolderSheet.open() }
    IconView { id: iconView; visible: Files.viewMode === "icons"
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        anchors.top: toolbar.bottom; anchors.bottom: pathBar.top
        anchors.bottomMargin: 6
        anchors.left: sidebar.right; anchors.leftMargin: 8
        anchors.right: info.visible ? info.left : parent.right
        anchors.rightMargin: 8
        onSelectionChanged: rows => win.setSelection(rows)
        onContextRequested: (row, x, y) => fileMenu.openAt(x, y)
        onBackgroundContext: (x, y) => bgMenu.openAt(x, y)
        onNewFolderRequested: newFolderSheet.open() }
    ColumnView { visible: Files.viewMode === "columns"
        anchors.top: toolbar.bottom; anchors.bottom: pathBar.top
        anchors.bottomMargin: 6
        anchors.left: sidebar.right; anchors.leftMargin: 8
        anchors.right: parent.right; anchors.rightMargin: 8 }
    GalleryView { id: gallery; visible: Files.viewMode === "gallery"
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        anchors.top: toolbar.bottom; anchors.bottom: pathBar.top
        anchors.bottomMargin: 6
        anchors.left: sidebar.right; anchors.leftMargin: 8
        anchors.right: info.visible ? info.left : parent.right
        anchors.rightMargin: 8
        onSelectionChanged: rows => win.setSelection(rows)
        onContextRequested: (row, x, y) => fileMenu.openAt(x, y)
        onBackgroundContext: (x, y) => bgMenu.openAt(x, y)
        onNewFolderRequested: newFolderSheet.open() }
    GetInfo { id: info
        visible: win.inspectorOn && win.selected >= 0 && Files.viewMode !== "columns"
        anchors.top: toolbar.bottom; anchors.bottom: pathBar.top
        anchors.bottomMargin: 6
        anchors.right: parent.right; anchors.rightMargin: 8
        width: 264; row: win.selected
        opacity: visible ? 1 : 0
        transform: Translate { x: info.visible ? 0 : 16
            Behavior on x { NumberAnimation { duration: Theme.springMs; easing.type: Easing.OutCubic } } }
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        onQuickLookRequested: quickLook.open() }
    // ---- Path bar: breadcrumbs + status ----
    GlassPanel { id: pathBar; anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        anchors.left: sidebar.right; anchors.leftMargin: 8
        anchors.right: parent.right; anchors.rightMargin: 8
        height: 32; radius: 16; color: Theme.capsule
        Row { anchors.left: parent.left; anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter; spacing: 2
            visible: Files.tagFilter.length === 0 && Files.specialMode.length === 0
            Repeater { model: Files.pathParts()
                delegate: Item { id: crumb
                    required property int index
                    required property string modelData
                    visible: crumb.index % 2 === 0
                    width: visible ? crumbText.implicitWidth + 20 : 0; height: 22
                    Text { id: crumbText; anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: crumb.modelData
                        color: crumb.index >= Files.pathParts().length - 2
                               ? Theme.text : Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.subhead
                        font.weight: crumb.index >= Files.pathParts().length - 2
                                     ? Font.DemiBold : Font.Normal }
                    GlassIcon { anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: crumb.index < Files.pathParts().length - 2
                        name: "chevron-right"; width: 10; height: 10
                        color: Theme.muted }
                    MouseArea { anchors.fill: parent
                        onClicked: Files.navigate(Files.pathParts()[crumb.index + 1]) } } } }
        Text { anchors.left: parent.left; anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            visible: Files.tagFilter.length > 0 || Files.specialMode.length > 0
            text: Files.specialMode === "recents" ? qsTr("Recently opened files")
                  : qsTr("Files tagged “%1”").arg(Files.tagFilter)
            color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead }
        Text { anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: win.selectedRows.length > 0
                  ? qsTr("%1 of %2 selected").arg(win.selectedRows.length).arg(Files.count)
                    + (Files.selectionSummary(win.selectedRows).length > 0
                       ? ", " + Files.selectionSummary(win.selectedRows) : "")
                  : qsTr("%1 items").arg(Files.count)
            color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead } }
    // ---- Menus ----
    GlassContextMenu { id: sortMenu
        model: [
            { label: qsTr("Sort by Name"), id: "name", checked: Files.sortKey === "name" },
            { label: qsTr("Sort by Date Modified"), id: "modified", checked: Files.sortKey === "modified" },
            { label: qsTr("Sort by Size"), id: "size", checked: Files.sortKey === "size" },
            { label: qsTr("Sort by Kind"), id: "kind", checked: Files.sortKey === "kind" },
            { separator: true },
            { label: qsTr("Ascending"), id: "asc", checked: Files.sortAscending },
            { label: qsTr("Show Hidden Files"), id: "hidden", checked: Files.showHidden },
            { label: qsTr("Search Subfolders"), id: "recursive", checked: Files.searchRecursive } ]
        onTriggered: (index, id) => {
            if (id === "asc") Files.sortAscending = !Files.sortAscending
            else if (id === "hidden") Files.showHidden = !Files.showHidden
            else if (id === "recursive") Files.searchRecursive = !Files.searchRecursive
            else Files.sortKey = id } }
    GlassContextMenu { id: fileMenu
        model: [
            { label: qsTr("Open"), id: "open", shortcut: "Return" },
            { label: qsTr("Quick Look"), id: "quicklook", shortcut: "Space" },
            { separator: true },
            { label: qsTr("Duplicate"), id: "duplicate", shortcut: "Ctrl+D" },
            { label: qsTr("Copy"), id: "copy", shortcut: "Ctrl+C" },
            { label: qsTr("Cut"), id: "cut", shortcut: "Ctrl+X" },
