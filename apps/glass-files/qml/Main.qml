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
            { label: qsTr("Rename…"), id: "rename", shortcut: "Return" },
            { separator: true },
            { label: qsTr("Get Info"), id: "info", shortcut: "Ctrl+I" },
            { separator: true },
            { label: qsTr("Compress…"), id: "compress" },
            { label: qsTr("Extract Here"), id: "extract" },
            { label: qsTr("Make Alias"), id: "alias" },
            { label: qsTr("Copy Path"), id: "copypath", shortcut: "Ctrl+Shift+C" },
            { label: qsTr("Checksum (SHA-256)…"), id: "checksum" },
            { label: qsTr("Rename Items…"), id: "batchrename" },
            { label: qsTr("Put Back"), id: "putback", enabled: Files.inTrash,
              why: qsTr("Only for items in Trash") },
            { separator: true },
            { label: qsTr("Move to Trash"), id: "trash", shortcut: "Delete", danger: true } ]
        onTriggered: (index, id) => win.fileAction(id) }
    GlassContextMenu { id: bgMenu
        model: [
            { label: qsTr("New Folder…"), id: "newfolder", shortcut: "Ctrl+Shift+N" },
            { label: qsTr("Paste"), id: "paste", shortcut: "Ctrl+V",
              enabled: Files.clipboardHasFiles,
              why: qsTr("Copy a file first") },
            { separator: true },
            { label: qsTr("Select All"), id: "selectall", shortcut: "Ctrl+A" },
            { label: qsTr("Show Hidden Files"), id: "hidden", checked: Files.showHidden },
            { separator: true },
            { label: qsTr("Go to Folder…"), id: "goto", shortcut: "Ctrl+Shift+G" },
            { label: qsTr("Open Terminal Here"), id: "terminal" },
            { label: qsTr("Undo %1").arg(Files.undoLabel), id: "undo",
              shortcut: "Ctrl+Z", enabled: Files.canUndo,
              why: qsTr("Nothing to undo") },
            { label: qsTr("Empty Trash…"), id: "emptytrash", danger: true,
              enabled: Files.inTrash && Files.count > 0,
              why: qsTr("Open Trash first") } ]
        onTriggered: (index, id) => {
            if (id === "newfolder") newFolderSheet.open()
            else if (id === "paste") Files.pasteHere()
            else if (id === "hidden") Files.showHidden = !Files.showHidden
            else if (id === "selectall") win.selectAll()
            else if (id === "goto") goToSheet.open()
            else if (id === "terminal") Files.openTerminalHere()
            else if (id === "undo") Files.undoLast()
            else if (id === "emptytrash") emptyTrashAlert.open() } }
    function selectAll() {
        let rows = []
        for (let i = 0; i < Files.count; ++i) rows.push(i)
        setSelection(rows)
    }
    function fileAction(id) {
        if (selected < 0) return
        if (id === "open") Files.openIndex(selected)
        else if (id === "quicklook") quickLook.open()
        else if (id === "duplicate") Files.duplicateIndex(selected)
        else if (id === "copy") Files.copyPaths(selectedPaths(), false)
        else if (id === "cut") Files.copyPaths(selectedPaths(), true)
        else if (id === "rename") renameSheet.open()
        else if (id === "info") inspectorOn = true
        else if (id === "compress") compressSheet.open()
        else if (id === "extract") Files.extractPath(selectedPaths()[0])
        else if (id === "alias") Files.makeAlias(selectedPaths())
        else if (id === "copypath") Files.copyPathText(selectedPaths())
        else if (id === "checksum") { win.checksum = Files.checksumPath(selectedPaths()[0]); checksumSheet.open() }
        else if (id === "batchrename") batchSheet.open()
        else if (id === "putback") Files.putBackPaths(selectedPaths())
        else if (id === "trash") Files.trashPaths(selectedPaths())
    }
    // ---- Sheets ----
    // Sheet field with real focus + base-name selection (Finder rename
    // grammar: the extension stays unselected). Local because the
    // shared GlassTextField exposes no focus/selection API.
    component SheetField: Rectangle {
        id: sf
        property alias text: sfInput.text
        property string placeholder: ""
        signal accepted()
        implicitHeight: 34; radius: 17
        color: Theme.capsule
        border.width: sfInput.activeFocus ? 2 : 1
        border.color: sfInput.activeFocus ? Theme.accent : Theme.hairline
        Behavior on border.color { ColorAnimation { duration: Theme.fadeMs } }
        TextInput { id: sfInput; anchors.fill: parent
            anchors.leftMargin: 14; anchors.rightMargin: 14
            verticalAlignment: TextInput.AlignVCenter; clip: true
            color: Theme.text; font.family: Theme.font
            font.pixelSize: Theme.fontSize
            selectionColor: Theme.selection; selectedTextColor: Theme.text
            onAccepted: sf.accepted() }
        Text { visible: sfInput.text.length === 0
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: sf.placeholder; color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
        function focusField() { sfInput.forceActiveFocus()
                                sfInput.cursorPosition = sfInput.text.length }
        function focusBaseName() {
            sfInput.forceActiveFocus()
            const dot = sfInput.text.lastIndexOf(".")
            sfInput.select(0, dot > 0 ? dot : sfInput.text.length) }
    }
    // Shared sheet footer: Cancel left of the primary verb, right-aligned
    // on one baseline (mac sheet grammar), 8px apart.
    component SheetButtons: Row {
        property string cancelLabel: qsTr("Cancel")
        property string primaryLabel: ""
        property bool primaryEnabled: true
        signal cancelled()
        signal confirmed()
        spacing: 8
        GlassButton { label: parent.cancelLabel
                      onClicked: parent.cancelled() }
        GlassButton { label: parent.primaryLabel; primary: true
                      enabled: parent.primaryEnabled
                      onClicked: if (parent.primaryEnabled)
                                     parent.confirmed() }
    }
    GlassSheet { id: newFolderSheet; title: qsTr("New Folder")
        sheetWidth: 420; sheetHeight: 216
        onVisibleChanged: if (visible) folderName.focusField()
        Column { spacing: 14; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: qsTr("In “%1”. Leave empty for “untitled folder”.")
                      .arg(win.folderTitle()) }
            SheetField { id: folderName; width: parent.width
                placeholder: Files.uniqueName(qsTr("untitled folder"))
                onAccepted: createFolderBtn.confirmed() }
            SheetButtons { id: createFolderBtn; anchors.right: parent.right
                primaryLabel: qsTr("Create")
                onCancelled: newFolderSheet.close()
                onConfirmed: {
                    Files.createFolder(folderName.text.trim().length > 0
                        ? folderName.text.trim() : qsTr("untitled folder"))
                    folderName.text = ""; newFolderSheet.close() } } } }
    GlassSheet { id: renameSheet; title: qsTr("Rename")
        sheetWidth: 440; sheetHeight: 244
        property string original: ""
        property string meta: ""
        onVisibleChanged: if (visible && win.selected >= 0) {
            const m = Files.infoMap(win.selected)
            renameSheet.original = m.name ? String(m.name) : ""
            renameSheet.meta = (m.kind || "") + " · " + (m.size || "")
            renameField.text = renameSheet.original
            renameField.focusBaseName() }
        Column { spacing: 14; width: parent.width
            Row { width: parent.width; spacing: 12
                FileIcon { width: 44; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    name: renameSheet.original
                    suffix: renameSheet.original.includes(".")
                        ? renameSheet.original.split(".").pop() : ""
                    kind: ""; isDir: false }
                Column { width: parent.width - 56; spacing: 2
                    anchors.verticalCenter: parent.verticalCenter
                    Text { width: parent.width; elide: Text.ElideMiddle
                        text: renameSheet.original; color: Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.title3
                        font.weight: Font.DemiBold }
                    Text { text: renameSheet.meta; color: Theme.muted
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead } } }
            SheetField { id: renameField; width: parent.width
                placeholder: qsTr("Name")
                onAccepted: renameBtn.confirmed() }
            SheetButtons { id: renameBtn; anchors.right: parent.right
                primaryLabel: qsTr("Rename")
                primaryEnabled: renameField.text.trim().length > 0
                    && renameField.text.trim() !== renameSheet.original
                    && !renameField.text.includes("/")
                onCancelled: renameSheet.close()
                onConfirmed: {
                    Files.renameIndex(win.selected,
                                      renameField.text.trim())
                    renameSheet.close() } } } }
    GlassSheet { id: goToSheet; title: qsTr("Go to Folder")
        sheetWidth: 460; sheetHeight: 216
        onVisibleChanged: if (visible) goToField.focusField()
        Column { spacing: 14; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: qsTr("Type a path. A file opens its containing folder.") }
            SheetField { id: goToField; width: parent.width
                placeholder: qsTr("~/Documents or /home/…")
                onAccepted: goToBtn.confirmed() }
            SheetButtons { id: goToBtn; anchors.right: parent.right
                primaryLabel: qsTr("Go")
                primaryEnabled: goToField.text.trim().length > 0
                onCancelled: goToSheet.close()
                onConfirmed: { if (Files.goToPath(goToField.text))
                                   goToSheet.close() } } } }
    GlassSheet { id: batchSheet; title: qsTr("Rename Items")
        sheetWidth: 480; sheetHeight: 336
        property int startAt: 1
        onVisibleChanged: if (visible) { batchSheet.startAt = 1
                                         batchField.focusField() }
        function preview() {
            const base = batchField.text.trim() || qsTr("Name")
            let lines = []
            const n = Math.min(3, win.selectedRows.length)
            for (let i = 0; i < n; ++i) {
                const m = Files.infoMap(win.selectedRows[i])
                const ext = (!m.isDir && m.suffix) ? "." + m.suffix : ""
                lines.push((m.name || "") + "  →  " + base + " "
                           + (batchSheet.startAt + i) + ext)
            }
            if (win.selectedRows.length > 3)
                lines.push(qsTr("…and %1 more")
                           .arg(win.selectedRows.length - 3))
            return lines.join("\n")
        }
        Column { spacing: 12; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: win.selectedRows.length === 1
                    ? qsTr("Renames 1 selected item, keeping its extension. Undo works.")
                    : qsTr("Renames %1 selected items, keeping extensions. Undo works.")
                      .arg(win.selectedRows.length) }
            SheetField { id: batchField; width: parent.width
                placeholder: qsTr("New name")
                onAccepted: batchBtn.confirmed() }
            Row { spacing: 8
                Text { text: qsTr("Start numbering at")
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize }
                GlassButton { label: "−"; enabled: batchSheet.startAt > 1
                    onClicked: batchSheet.startAt-- }
                Text { text: batchSheet.startAt
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28; horizontalAlignment: Text.AlignHCenter
                    color: Theme.text; font.family: Theme.monoFont
                    font.pixelSize: Theme.fontSize }
                GlassButton { label: "+"
                    onClicked: batchSheet.startAt++ } }
            Rectangle { width: parent.width; radius: 12
                color: Theme.grouped
                height: batchPreview.implicitHeight + 24
                Text { id: batchPreview
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right; anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    text: batchSheet.preview(); color: Theme.text
                    font.family: Theme.monoFont
                    font.pixelSize: Theme.callout; lineHeight: 1.45
                    elide: Text.ElideMiddle } }
            SheetButtons { id: batchBtn; anchors.right: parent.right
                primaryLabel: qsTr("Rename")
                primaryEnabled: batchField.text.trim().length > 0
                    && !batchField.text.includes("/")
                onCancelled: batchSheet.close()
                onConfirmed: {
                    Files.batchRename(win.selectedPaths(),
                                      batchField.text.trim(),
                                      batchSheet.startAt)
                    batchSheet.close() } } } }
    GlassSheet { id: compressSheet; title: qsTr("Compress")
        sheetWidth: 460; sheetHeight: 284
        onVisibleChanged: if (visible) {
            if (win.selectedRows.length === 1) {
                const m = Files.infoMap(win.selected)
                const nm = String(m.name || qsTr("Archive"))
                const dot = nm.lastIndexOf(".")
                archiveField.text = (!m.isDir && dot > 0)
                    ? nm.substring(0, dot) : nm
            } else archiveField.text = qsTr("Archive")
            archiveField.focusBaseName() }
        Column { spacing: 12; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: (win.selectedRows.length === 1
                       ? qsTr("1 item") : qsTr("%1 items")
                         .arg(win.selectedRows.length))
                    + (Files.selectionSummary(win.selectedRows).length > 0
                       ? " · " + Files.selectionSummary(win.selectedRows)
                       : "")
                    + qsTr(" — creates a .zip in “%1”. Files are stored "
                           + "without recompression, so it may not be "
                           + "much smaller. Undo works.")
                      .arg(win.folderTitle()) }
            Row { width: parent.width; spacing: 8
                SheetField { id: archiveField
                    width: parent.width - 44
                    placeholder: qsTr("Archive name")
                    onAccepted: compressBtn.confirmed() }
                Text { text: ".zip"; anchors.verticalCenter: parent.verticalCenter
                    color: Theme.muted; font.family: Theme.monoFont
                    font.pixelSize: Theme.fontSize } }
            SheetButtons { id: compressBtn; anchors.right: parent.right
                primaryLabel: qsTr("Compress")
                primaryEnabled: archiveField.text.trim().length > 0
                    && !archiveField.text.includes("/")
                onCancelled: compressSheet.close()
                onConfirmed: {
                    Files.compressPathsAs(win.selectedPaths(),
                                          archiveField.text.trim())
                    compressSheet.close() } } } }
    GlassSheet { id: checksumSheet; title: qsTr("Checksum")
        sheetWidth: 520; sheetHeight: 240
        Column { spacing: 10; width: parent.width
            Text { width: parent.width; elide: Text.ElideMiddle
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
                text: win.checksum ? (win.checksum.name || "") : "" }
            Text { width: parent.width; wrapMode: Text.WrapAnywhere
                color: Theme.muted; font.family: Theme.monoFont
                font.pixelSize: Theme.callout; lineHeight: 1.4
                text: win.checksum ? (win.checksum.error
                    || ("SHA-256  " + win.checksum.sha256 + "\n"
                        + win.checksum.size)) : "" }
            Row { spacing: 8; anchors.right: parent.right
                GlassButton { label: qsTr("Copy")
                    enabled: win.checksum !== null && !win.checksum.error
                    onClicked: Files.copyPathText([win.checksum.sha256]) }
                GlassButton { label: qsTr("Done"); primary: true
                    onClicked: checksumSheet.close() } } } }
    GlassAlert { id: emptyTrashAlert
        title: qsTr("Empty Trash?")
        message: Files.count === 1
            ? qsTr("1 item will be permanently deleted. This cannot be undone.")
            : qsTr("%1 items will be permanently deleted. This cannot be undone.").arg(Files.count)
        confirmLabel: qsTr("Empty Trash"); destructive: true
        onConfirmed: Files.emptyTrash() }
    // ---- Quick Look ----
    Item { id: quickLook; anchors.fill: parent; visible: false; z: 5000
        property var info: ({})
        property string textPreview: ""
        function open() {
            if (win.selected < 0) return
            info = Files.infoMap(win.selected)
            textPreview = info.isImage || info.isDir ? ""
                          : Files.previewText(info.path)
            visible = true; forceActiveFocus()
        }
        function close() { visible = false }
        focus: visible
        Keys.onEscapePressed: close()
        Keys.onSpacePressed: close()
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.55)
            MouseArea { anchors.fill: parent; onClicked: quickLook.close() } }
        GlassPanel { anchors.centerIn: parent
            scale: quickLook.visible ? 1 : 0.97
            Behavior on scale { NumberAnimation { duration: Theme.springMs; easing.type: Easing.OutCubic } }
            width: Math.min(win.width - 120, 760)
            height: Math.min(win.height - 120, 560); radius: 18
            Column { anchors.fill: parent; anchors.margins: 20; spacing: 10
                Row { width: parent.width; spacing: 10
                    Column { width: parent.width - 110; spacing: 2
                        Text { text: quickLook.info.name || ""; color: Theme.text
                            font.family: Theme.font; font.pixelSize: Theme.title3
                            font.weight: Font.DemiBold; elide: Text.ElideMiddle
                            width: parent.width }
                        Text { text: (quickLook.info.kind || "") + " · "
                                     + (quickLook.info.size || "")
                            color: Theme.muted; font.family: Theme.font
                            font.pixelSize: Theme.subhead } }
                    GlassButton { label: qsTr("Open"); primary: true
                        onClicked: { Files.openIndex(win.selected)
                                     quickLook.close() } }
                    GlassGroup { GlassIconButton { icon: "x"
                        label: qsTr("Close"); onClicked: quickLook.close() } } }
                Item { width: parent.width; height: parent.height - 76
                    Image { anchors.fill: parent
                        visible: quickLook.info.isImage === true
                        source: visible ? Files.fileUrl(quickLook.info.path) : ""
                        asynchronous: true; fillMode: Image.PreserveAspectFit }
                    FileIcon { anchors.centerIn: parent
                        visible: quickLook.info.isImage !== true
                                 && quickLook.textPreview.length === 0
                        width: 160; height: 160
                        name: quickLook.info.name || ""
                        suffix: quickLook.info.suffix || ""
                        kind: quickLook.info.kind || ""
                        isDir: quickLook.info.isDir === true }
                    Flickable { anchors.fill: parent; clip: true
                        visible: quickLook.textPreview.length > 0
                        contentHeight: previewTextItem.implicitHeight
                        Text { id: previewTextItem; width: parent.width
                            text: quickLook.textPreview; color: Theme.text
                            font.family: Theme.monoFont; font.pixelSize: 12
                            wrapMode: Text.Wrap } } } } } }
    // Error banner (exact backend errors)
    GlassPanel { visible: win.errorText.length > 0; z: 10
        anchors.bottom: pathBar.top; anchors.bottomMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: errorLabel.width + 28; height: errorLabel.implicitHeight + 18
        radius: 12
        Text { id: errorLabel; anchors.centerIn: parent
            width: Math.min(win.width - 68, 520)
            text: win.errorText; color: Theme.danger
            font.family: Theme.font; font.pixelSize: Theme.fontSize
            wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter } }
    GlassPanel { visible: win.noticeText.length > 0 && win.errorText.length === 0; z: 10
        anchors.bottom: pathBar.top; anchors.bottomMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: noticeLabel.width + 28; height: noticeLabel.implicitHeight + 18
        radius: 12
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Text { id: noticeLabel; anchors.centerIn: parent
            width: Math.min(win.width - 68, 520)
            text: win.noticeText; color: Theme.text
            font.family: Theme.font; font.pixelSize: Theme.fontSize
            wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter } }
    // ---- Shortcuts ----
    Shortcut { sequence: "Ctrl+Shift+N"; onActivated: newFolderSheet.open() }
    Shortcut { sequence: "Ctrl+1"; onActivated: Files.viewMode = "icons" }
    Shortcut { sequence: "Ctrl+2"; onActivated: Files.viewMode = "list" }
    Shortcut { sequence: "Ctrl+3"; onActivated: { Files.clearTag(); Files.viewMode = "columns" } }
    Shortcut { sequence: "Ctrl+4"; onActivated: Files.viewMode = "gallery" }
    Shortcut { sequence: "Ctrl+A"; onActivated: win.selectAll() }
    Shortcut { sequence: "Ctrl+C"; onActivated: if (win.selected >= 0) Files.copyPaths(win.selectedPaths(), false) }
    Shortcut { sequence: "Ctrl+X"; onActivated: if (win.selected >= 0) Files.copyPaths(win.selectedPaths(), true) }
    Shortcut { sequence: "Ctrl+V"; onActivated: Files.pasteHere() }
    Shortcut { sequence: "Ctrl+D"; onActivated: if (win.selected >= 0) Files.duplicateIndex(win.selected) }
    Shortcut { sequence: "Ctrl+I"; onActivated: win.inspectorOn = true }
    Shortcut { sequence: "Ctrl+H"; onActivated: Files.showHidden = !Files.showHidden }
    Shortcut { sequence: "Delete"; onActivated: if (win.selected >= 0) Files.trashPaths(win.selectedPaths()) }
    Shortcut { sequence: "Space"; onActivated: if (win.selected >= 0 && !quickLook.visible) quickLook.open() }
    Shortcut { sequence: "Return"; onActivated: if (win.selected >= 0) Files.openIndex(win.selected) }
    Shortcut { sequence: "Backspace"; onActivated: Files.goUp() }
    Shortcut { sequence: "Ctrl+F"; onActivated: searchField.focusInput() }
    Shortcut { sequence: "Ctrl+Z"; onActivated: Files.undoLast() }
    Shortcut { sequence: "Ctrl+Shift+G"; onActivated: goToSheet.open() }
    Shortcut { sequence: "Ctrl+Shift+C"; onActivated: if (win.selected >= 0) Files.copyPathText(win.selectedPaths()) }
    Shortcut { sequence: "Down"; onActivated: {
        const n = Math.min(Files.count - 1, win.selected + 1)
        if (n >= 0) win.setSelection([n]) } }
    Shortcut { sequence: "Up"; onActivated: {
        const n = Math.max(0, win.selected - 1)
        if (Files.count > 0) win.setSelection([n]) } }
}
