import QtQuick
import GlassUI
import GlassFiles
// One Files pane: its own model (path/history/filter), its own
// selection, the four views, and a background DropArea for internal
// + external file urls. Main owns two of these in dual-pane mode and
// one otherwise; the inactive pane keeps its selection, dimmed.
// Drop semantics (move/copy/mixed, guards, undo) live in the
// backend via Main.performDrop, shared with folder/sidebar drops.
Item {
    id: root
    property var model: Files
    property string paneId: ""
    property bool active: true
    property bool dual: false
    property var dropHandler: null
    property var springLoader: null
    property var selectedRows: []
    property var columnPaths: []
    readonly property int selectedCount:
        model.viewMode === "columns" ? columnPaths.length
                                     : selectedRows.length
    readonly property int selected: selectedRows.length > 0
                                    ? selectedRows[0] : -1
    readonly property bool scrolledTop:
        model.viewMode === "list" ? fileList.scrolledTop
        : model.viewMode === "icons" ? iconView.scrolledTop
        : model.viewMode === "gallery" ? gallery.scrolledTop
        : false
    signal activated()
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal newFolderRequested()
    focus: active
    function setSelection(rows) {
        selectedRows = rows
        fileList.selectedRows = rows
        iconView.selectedRows = rows
        gallery.selectedRows = rows
    }
    // Screenshot QA: select one row the way a click would
    // (columns drill/preview, grids/list highlight+inspector).
    function qaSelect(row) {
        if (model.viewMode === "columns") {
            const list = model.entriesFor(model.path)
            if (row >= 0 && row < list.length)
                columnView.select(0, list[row], 0, row)
        } else if (row >= 0 && row < model.count)
            setSelection([row])
    }
    function selectedPaths() {
        if (model.viewMode === "columns") return columnPaths.slice()
        let out = []
        for (let i = 0; i < selectedRows.length; ++i) {
            const m = model.infoMap(selectedRows[i])
            if (m.path) out.push(m.path)
        }
        return out
    }
    // One arrow-key path for every view: columns move inside the
    // Miller column, grids step by a row, list by one; the new
    // selection is always scrolled into view.
    function moveSelection(dir, horizontal) {
        if (model.viewMode === "columns") {
            if (horizontal) columnView.moveColumn(dir)
            else columnView.moveSelection(dir)
            return
        }
        if (model.count === 0) return
        var step = dir
        if (!horizontal && model.viewMode === "icons")
            step = dir * iconView.stride()
        else if (!horizontal && model.viewMode === "gallery")
            step = dir * gallery.stride()
        var cur = selected
        var next = cur < 0 ? (dir > 0 ? 0 : model.count - 1)
                   : Math.max(0, Math.min(model.count - 1, cur + step))
        setSelection([next])
        if (model.viewMode === "list") fileList.ensureVisible(next)
        else if (model.viewMode === "icons") iconView.ensureVisible(next)
        else if (model.viewMode === "gallery") gallery.ensureVisible(next)
    }
    // Return/Enter on the selection, every view: columns keep
    // theirs as paths (selectedRows is empty there, so the old
    // openIndex(selected) shortcut silently did nothing).
    function openSelected() {
        if (model.viewMode === "columns") {
            if (columnPaths.length === 1)
                model.openPath(columnPaths[0])
        } else if (selected >= 0) model.openIndex(selected)
    }
    function selectAll() {
        if (model.viewMode === "columns") { columnView.selectAll(); return }
        let rows = []
        for (let i = 0; i < model.count; ++i) rows.push(i)
        setSelection(rows)
    }
    function title() {
        if (model.specialMode === "recents") return qsTr("Recents")
        if (model.specialMode === "alltags") return qsTr("All Tags")
        if (model.specialMode === "saved")
            return model.activeSavedSearch
        if (model.tagFilter.length > 0)
            return qsTr("Tag: %1").arg(model.tagFilter)
        if (model.path === model.standardPath("trash"))
            return qsTr("Trash")
        if (model.path === model.standardPath("home"))
            return qsTr("Home")
        const parts = model.path.split("/").filter(
                          function(p) { return p.length > 0 })
        return parts.length > 0 ? parts[parts.length - 1]
                                : qsTr("Computer")
    }
    // Navigation in this pane clears only this pane's selection;
    // columns/tag/recents cannot combine (Miller needs a real folder).
    // In-place reorder (tag edit while grouped by tags): capture
    // the selected paths before the rows move, remap them after,
    // so selection/inspector stay on the same files.
    property var reorderPaths: []
    Connections { target: root.model as QtObject
        function onEntriesWillReorder() {
            root.reorderPaths = root.selectedPaths() }
        function onEntriesReordered() {
            if (root.model.viewMode === "columns") return
            let rows = []
            for (let i = 0; i < root.reorderPaths.length; ++i) {
                const r = root.model.rowForPath(root.reorderPaths[i])
                if (r >= 0) rows.push(r) }
            root.reorderPaths = []
            root.setSelection(rows) }
        function onPathChanged() {
            root.setSelection([])
            if ((root.model.tagFilter.length > 0
                    || root.model.specialMode.length > 0)
                    && root.model.viewMode === "columns")
                root.model.viewMode = "list"
        }
        function onViewModeChanged() {
            if (root.model.viewMode === "columns") root.setSelection([])
        } }
    // Any press inside the pane makes it the keyboard pane; child
    // handlers still receive the press (TapHandler only observes).
    TapHandler { acceptedButtons: Qt.LeftButton | Qt.RightButton
        onTapped: { root.activated(); root.forceActiveFocus() } }
    // Pane header (dual mode only): which folder, how much, and the
    // accent dot on the keyboard pane. Single mode keeps the
    // toolbar title + bottom path bar, mac grammar.
    Item { id: header; visible: root.dual
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: visible ? 36 : 0
        Rectangle { anchors.left: parent.left; anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 7; height: 7; radius: 3.5
            color: root.active ? Theme.accentText : Theme.muted }
        Text { anchors.left: parent.left; anchors.leftMargin: 28
            anchors.verticalCenter: parent.verticalCenter
            text: root.title()
            color: root.active ? Theme.text : Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize
            font.weight: root.active ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
            width: Math.max(0, parent.width * 0.45 - 28) }
        Text { anchors.right: parent.right; anchors.rightMargin: 14
            anchors.left: parent.left; anchors.leftMargin: parent.width * 0.5
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight; elide: Text.ElideMiddle
            text: root.model.specialMode.length > 0
                  ? qsTr("%1 items").arg(root.model.count)
                  : root.model.path + "  ·  "
                    + qsTr("%1 items").arg(root.model.count)
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.leftMargin: 14; anchors.right: parent.right
            anchors.rightMargin: 14; height: 1; color: Theme.separator } }
    Item { id: body
        anchors.top: header.bottom; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right
        FileList { id: fileList; anchors.fill: parent
            visible: root.model.viewMode === "list"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: rows => root.setSelection(rows)
            onContextRequested: (row, x, y) => root.contextRequested(row, x, y)
            onBackgroundContext: (x, y) => root.backgroundContext(x, y)
            onNewFolderRequested: root.newFolderRequested() }
        IconView { id: iconView; anchors.fill: parent
            visible: root.model.viewMode === "icons"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: rows => root.setSelection(rows)
            onContextRequested: (row, x, y) => root.contextRequested(row, x, y)
            onBackgroundContext: (x, y) => root.backgroundContext(x, y)
            onNewFolderRequested: root.newFolderRequested() }
        ColumnView { id: columnView; anchors.fill: parent
            visible: root.model.viewMode === "columns"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: paths => root.columnPaths = paths }
        GalleryView { id: gallery; anchors.fill: parent
            visible: root.model.viewMode === "gallery"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: rows => root.setSelection(rows)
            onContextRequested: (row, x, y) => root.contextRequested(row, x, y)
            onBackgroundContext: (x, y) => root.backgroundContext(x, y)
            onNewFolderRequested: root.newFolderRequested() }
        // Background drop: the pane's current folder. Folder rows
        // inside the views are deeper DropAreas and win over this.
        // Recents/tag views have no folder to drop into: refuse.
        DropArea { id: paneDrop; anchors.fill: parent
            keys: ["text/uri-list"]
            property string dropAction: ""
            // Stand down while a folder row inside a view is the
            // hovered drop target: overlapping DropAreas would
            // otherwise both accept and transfer twice.
            enabled: root.model.specialMode.length === 0
                     && root.model.tagFilter.length === 0
                     && !root.model.inArchive
                     && fileList.folderDropHover === 0
                     && iconView.folderDropHover === 0
                     && gallery.folderDropHover === 0
                     && columnView.folderDropHover === 0
            onEntered: drag => {
                dropAction = root.dropHandler
                    ? root.dropHandler("probe", drag, root.model.path,
                                       root.model) : ""
                if (dropAction.length > 0)
                    drag.accept(dropAction === "move" ? Qt.MoveAction
                                                       : Qt.CopyAction)
                else drag.accepted = false }
            onExited: dropAction = ""
            onDropped: drop => {
                if (root.springLoader) root.springLoader.commit()
                const a = root.dropHandler
                    ? root.dropHandler("drop", drop, root.model.path,
                                       root.model) : ""
                dropAction = ""
                if (a.length > 0)
                    drop.accept(a === "move" ? Qt.MoveAction : Qt.CopyAction)
                else drop.accepted = false }
            Rectangle { anchors.fill: parent; anchors.margins: 6
                radius: Theme.radiusCard; visible: opacity > 0.01
                opacity: paneDrop.containsDrag
                         && paneDrop.dropAction.length > 0 ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs } }
                color: Theme.dark ? Qt.rgba(1, 1, 1, 0.07)
                                  : Qt.rgba(0, 0, 0, 0.05)
                border.width: 2; border.color: Theme.focusRing
                Rectangle { anchors.top: parent.top; anchors.topMargin: 12
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(dropLabel.implicitWidth + 28,
                                    parent.width - 32)
                    height: 30
                    radius: height / 2; color: Theme.panelColor
                    border.width: 1; border.color: Theme.hairline
                    Text { id: dropLabel; anchors.centerIn: parent
                        width: Math.min(implicitWidth,
                                        parent.parent.width - 60)
                        elide: Text.ElideMiddle
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.weight: Font.DemiBold
                        text: paneDrop.dropAction === "copy"
                              ? qsTr("Copy to %1").arg(root.title())
                              : paneDrop.dropAction === "mixed"
                              ? qsTr("Move / Copy to %1").arg(root.title())
                              : qsTr("Move to %1").arg(root.title()) } } } }
    }
    // Keyboard-pane ring in dual mode (neutral, stronger when active).
    Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
        color: "transparent"
        visible: root.dual; z: 20
        border.width: root.active ? 2 : 1
        border.color: root.active ? Theme.focusRing : Theme.hairline }
}
