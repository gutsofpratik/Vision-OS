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
    // batch702 F7: the arrow anchor is the last-clicked row, not
    // click-order [0] (Ctrl-click 9 then 2 stepped Down from 9).
    property int anchorRow: -1
    // batch702 F2: selection identity cache. reload() re-rows the
    // model on filter/refresh/sort/external change and emits
    // pathChanged either way; row indices alone then point at
    // different files (or the selection was silently cleared).
    // Cache the paths at selection time, remap on same-location
    // reload, clear only when the location itself changed.
    property var selectionPathsCache: []
    property string lastLocation: ""
    function locationKey() {
        return model.path + "|" + model.specialMode + "|"
               + model.tagFilter + "|" + model.activeSavedSearch }
    signal middleRequested(string path, bool isDir) // batch962
    readonly property int selectedCount:
        model.viewMode === "columns" ? columnPaths.length
                                     : selectedRows.length
    // batch702 F3: columns selection is real selection (Space,
    // Ctrl+D, menus); primaryPath is its anchor item.
    readonly property bool hasSelection: selectedCount > 0
    readonly property string primaryPath:
        model.viewMode === "columns"
            ? (columnPaths.length > 0 ? columnPaths[columnPaths.length - 1] : "")
            : (selected >= 0 && model.infoMap(selected).path
               ? String(model.infoMap(selected).path) : "")
    readonly property int selected:
        model.viewMode === "columns"
            ? (columnPaths.length > 0
               ? model.rowForPath(columnPaths[columnPaths.length - 1]) : -1)
            : (selectedRows.indexOf(anchorRow) >= 0 ? anchorRow
               : (selectedRows.length > 0 ? selectedRows[0] : -1))
    readonly property bool scrolledTop:
        model.viewMode === "list" ? fileList.scrolledTop
        : model.viewMode === "icons" ? iconView.scrolledTop
        : model.viewMode === "gallery" ? gallery.scrolledTop
        : columnView.scrolledTop
    signal activated()
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal newFolderRequested()
    // batch702 F4: tabbable pane with a visible ring; no focus:
    // active binding pulling focus back from search/rename.
    activeFocusOnTab: dual
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("%1 pane%2").arg(title())
                     .arg(active ? qsTr(", active") : "")
    onModelChanged: { lastLocation = locationKey()
                      selectionPathsCache = [] }
    Component.onCompleted: lastLocation = locationKey()
    function setSelection(rows) {
        const added = rows.filter(r => selectedRows.indexOf(r) < 0)
        if (rows.length === 1) anchorRow = rows[0]
        else if (added.length === 1) anchorRow = added[0]
        else if (rows.indexOf(anchorRow) < 0)
            anchorRow = rows.length > 0 ? rows[rows.length - 1] : -1
        selectedRows = rows
        selectionPathsCache = model.viewMode === "columns"
                              ? [] : selectedPaths()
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
    // Keyboard grammar (batch697 testing694 F7): Shift+arrow
    // extends from an anchor, Home/End/Page jump, type-select
    // by first letters (Finder), shared by every view.
    property string typeBuffer: ""
    property double typeStamp: 0
    function ensureRowVisible(row) {
        if (model.viewMode === "list") fileList.ensureVisible(row)
        else if (model.viewMode === "icons") iconView.ensureVisible(row)
        else if (model.viewMode === "gallery") gallery.ensureVisible(row) }
    function selectRange(to, extend) {
        if (model.count === 0) return
        const next = Math.max(0, Math.min(model.count - 1, to))
        if (extend && anchorRow >= 0) {
            let rows = []
            for (let i = Math.min(anchorRow, next);
                 i <= Math.max(anchorRow, next); ++i) rows.push(i)
            setSelection(rows)
        } else { anchorRow = next; setSelection([next]) }
        ensureRowVisible(next) }
    function jumpSelection(where, extend) {
        if (model.viewMode === "columns") {
            columnView.jumpSelection(
                where === "pageUp" ? "pageup"
                : where === "pageDown" ? "pagedown" : where)
            return }
        if (model.count === 0) return
        const page = model.viewMode === "icons" ? iconView.stride() * 4
                   : model.viewMode === "gallery" ? gallery.stride() * 4
                   : 10
        const cur = selected < 0 ? 0 : selected
        selectRange(where === "home" ? 0
                    : where === "end" ? model.count - 1
                    : where === "pageUp" ? cur - page
                    : cur + page, extend) }
    function typeSelect(ch) {
        if (model.viewMode === "columns") {
            columnView.typeAhead(ch); return }
        if (model.count === 0) return
        const now = Date.now()
        typeBuffer = now - typeStamp > 900 ? ch : typeBuffer + ch
        typeStamp = now
        const needle = typeBuffer.toLowerCase()
        const start = selected < 0 ? 0 : selected
        for (let k = 0; k < model.count; ++k) {
            const i = (start + k) % model.count
            const e = model.entryForRow(i)
            const nm = String(e.displayName || e.name || "")
            if (nm.toLowerCase().indexOf(needle) === 0) {
                selectRange(i, false); return } } }
    function moveSelection(dir, horizontal, extend) {
        if (model.viewMode === "columns") {
            if (extend && !horizontal) columnView.extendSelection(dir)
            else if (horizontal) columnView.moveColumn(
                LayoutMirroring.enabled ? -dir : dir)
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
        if (extend && selectedRows.indexOf(anchorRow) < 0)
            anchorRow = cur
        // Shift-extend steps from the far edge of the range.
        if (extend && anchorRow >= 0 && selectedRows.length > 0)
            cur = dir > 0 ? selectedRows[selectedRows.length - 1]
                          : selectedRows[0]
        var next = cur < 0 ? (dir > 0 ? 0 : model.count - 1)
                   : Math.max(0, Math.min(model.count - 1, cur + step))
        // batch702 F7: horizontal stops at the visual row edge
        // (Finder), never wraps to the next row.
        if (horizontal && cur >= 0
                && (model.viewMode === "icons"
                    || model.viewMode === "gallery")) {
            const stride = model.viewMode === "icons"
                           ? iconView.stride() : gallery.stride()
            if ((dir > 0 && cur % stride === stride - 1)
                    || (dir < 0 && cur % stride === 0)) return
        }
        // Grouped grids step visually (batch704 F4): Down
        // from an incomplete last row lands in the same
        // column of the next group, not a blind +stride.
        if (!horizontal && cur >= 0
                && (model.viewMode === "icons"
                    || model.viewMode === "gallery")) {
            const gv = model.viewMode === "icons" ? iconView
                                                  : gallery
            if (gv.groupedActive)
                next = gv.groupedVerticalTarget(cur, dir)
        }
        selectRange(next, extend === true)
    }
    // batch962: middle-click opens a folder in a new tab
    // (Main handles middleRequested); rows report by index.
    function middleRow(row) {
        const m = model.infoMap(row)
        if (m.path) middleRequested(m.path, m.isDir === true)
    }
    function typeAhead(ch) {
        if (model.viewMode === "columns")
            return columnView.typeAhead(ch)
        typeSelect(ch); return true
    }
    // Return/Enter on the selection, every view: columns keep
    // theirs as paths (selectedRows is empty there, so the old
    // openIndex(selected) shortcut silently did nothing).
    function openSelected() {
        // batch702 F3: Return opens every selected item (Finder);
        // a single folder navigates, as before.
        const paths = selectedPaths()
        for (let i = 0; i < paths.length; ++i)
            model.openPath(paths[i])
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
    function remapSelectionByPath() {
        if (model.viewMode === "columns") return
        let rows = []
        for (let i = 0; i < selectionPathsCache.length; ++i) {
            const r = model.rowForPath(selectionPathsCache[i])
            if (r >= 0) rows.push(r) }
        setSelection(rows) }
    Connections { target: root.model as QtObject
        function onEntriesReordered() { root.remapSelectionByPath() }
        function onPathChanged() {
            // batch702 F2/F5: reload() emits pathChanged for both
            // navigation and in-place re-rowing. Location change
            // clears; same location remaps by identity and
            // re-probes a live drop against the new rows/path.
            const key = root.locationKey()
            if (key !== root.lastLocation) {
                root.lastLocation = key
                root.setSelection([])
            } else root.remapSelectionByPath()
            paneDrop.reprobe()
            if ((root.model.tagFilter.length > 0
                    || root.model.specialMode.length > 0)
                    && root.model.viewMode === "columns")
                root.model.viewMode = "list"
        }
        function onViewModeChanged() {
            if (root.model.viewMode === "columns") root.setSelection([])
        } }
    // batch702 F1/F4: any press (left/right/middle) inside the
    // pane makes it the keyboard pane ON PRESS, before any
    // context menu is built from the active pane; child handlers
    // still receive the press (TapHandler only observes). Only a
    // left tap away from the scrollbar edge takes keyboard focus,
    // so right-clicking never steals typing from search/rename.
    TapHandler {
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        onPressedChanged: if (pressed) root.activated()
        onTapped: (eventPoint, button) => {
            if (button === Qt.LeftButton
                    && eventPoint.position.x < root.width - 16)
                root.forceActiveFocus() } }
    // Pane header (dual mode only): which folder, how much, and the
    // accent dot on the keyboard pane. Single mode keeps the
    // toolbar title + bottom path bar, mac grammar.
    Item { id: header; visible: root.dual
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: visible ? 36 : 0
        // batch702 F9: mirror in RTL, literal folder names,
        // plural count, count-only detail at narrow widths.
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        Rectangle { anchors.left: parent.left; anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 7; height: 7; radius: 3.5
            color: root.active ? Theme.accentText : Theme.muted }
        Text { anchors.left: parent.left; anchors.leftMargin: 28
            anchors.verticalCenter: parent.verticalCenter
            text: root.title(); textFormat: Text.PlainText
            color: root.active ? Theme.text : Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize
            font.weight: root.active ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
            width: Math.max(0, parent.width * (parent.width < 360
                                               ? 0.58 : 0.45) - 28) }
        Text { anchors.right: parent.right; anchors.rightMargin: 14
            anchors.left: parent.left; anchors.leftMargin: parent.width * 0.5
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight; elide: Text.ElideMiddle
            textFormat: Text.PlainText
            text: root.model.specialMode.length > 0
                      || parent.width < 360
                  ? qsTr("%n item(s)", "", root.model.count)
                  : root.model.path + "  ·  "
                    + qsTr("%n item(s)", "", root.model.count)
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.leftMargin: 14; anchors.right: parent.right
            anchors.rightMargin: 14; height: 1; color: Theme.separator } }
    Item { id: body
        anchors.top: header.bottom; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right
        FileList { id: fileList; anchors.fill: parent
            // batch702 F8: outgoing view stays visible while
            // it fades; only the current view takes input.
            visible: opacity > 0.01
                     || root.model.viewMode === "list"
            enabled: root.model.viewMode === "list"
            opacity: root.model.viewMode === "list" ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: rows => root.setSelection(rows)
            onContextRequested: (row, x, y) => root.contextRequested(row, x, y)
            onBackgroundContext: (x, y) => root.backgroundContext(x, y)
            onNewFolderRequested: root.newFolderRequested()
            onMiddleRequested: row => root.middleRow(row) }
        IconView { id: iconView; anchors.fill: parent
            // batch702 F8: outgoing view stays visible while
            // it fades; only the current view takes input.
            visible: opacity > 0.01
                     || root.model.viewMode === "icons"
            enabled: root.model.viewMode === "icons"
            opacity: root.model.viewMode === "icons" ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: rows => root.setSelection(rows)
            onContextRequested: (row, x, y) => root.contextRequested(row, x, y)
            onBackgroundContext: (x, y) => root.backgroundContext(x, y)
            onNewFolderRequested: root.newFolderRequested()
            onMiddleRequested: row => root.middleRow(row) }
        ColumnView { id: columnView; anchors.fill: parent
            // batch702 F8: outgoing view stays visible while
            // it fades; only the current view takes input.
            visible: opacity > 0.01
                     || root.model.viewMode === "columns"
            enabled: root.model.viewMode === "columns"
            opacity: root.model.viewMode === "columns" ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: paths => root.columnPaths = paths
            onContextRequested: (row, x, y) => root.contextRequested(row, x, y)
            onBackgroundContext: (x, y) => root.backgroundContext(x, y)
            onNewFolderRequested: root.newFolderRequested()
            onMiddleRequested: (path, isDir) => root.middleRequested(path, isDir) }
        GalleryView { id: gallery; anchors.fill: parent
            // batch702 F8: outgoing view stays visible while
            // it fades; only the current view takes input.
            visible: opacity > 0.01
                     || root.model.viewMode === "gallery"
            enabled: root.model.viewMode === "gallery"
            opacity: root.model.viewMode === "gallery" ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            model: root.model; paneId: root.paneId
            paneActive: root.active; dropHandler: root.dropHandler
            springLoader: root.springLoader
            onPaneActivated: root.activated()
            onSelectionChanged: rows => root.setSelection(rows)
            onContextRequested: (row, x, y) => root.contextRequested(row, x, y)
            onBackgroundContext: (x, y) => root.backgroundContext(x, y)
            onNewFolderRequested: root.newFolderRequested()
            onMiddleRequested: row => root.middleRow(row) }
        // batch962 F8 real empty states (was blank zebra/grid).
        Text { anchors.centerIn: parent; z: 4
            width: parent.width - 48
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: root.model.count === 0
                     && root.model.filter.length === 0
            text: root.model.specialMode === "recents"
                  ? qsTr("No recent files")
                  : root.model.specialMode === "saved"
                  ? qsTr("No files match this saved search")
                  : root.model.tagFilter.length > 0
                  ? qsTr("No files tagged \u201c%1\u201d")
                        .arg(root.model.tagFilter)
                  : root.model.path
                        === root.model.standardPath("trash")
                  ? qsTr("Trash is empty")
                  : qsTr("This folder is empty")
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.fontSize
            Accessible.role: Accessible.StaticText
            Accessible.name: text }
        // Background drop: the pane's current folder. Folder rows
        // inside the views are deeper DropAreas and win over this.
        // Recents/tag views have no folder to drop into: refuse.
        // batch702 F5: covers the dual header too (negative top
        // margin), re-probes when the drag moves (modifier /
        // proposed-action change), the path springs, or the
        // folder-hover gate flips mid-drag.
        DropArea { id: paneDrop; anchors.fill: parent
            anchors.topMargin: -header.height
            keys: ["text/uri-list"]
            property string dropAction: ""
            property var dragEvent: null
            function visibleHover() {
                // batch702 F8: only the visible view's folder
                // hover gates the pane drop, never a hidden view's.
                return root.model.viewMode === "list"
                       ? fileList.folderDropHover
                       : root.model.viewMode === "icons"
                       ? iconView.folderDropHover
                       : root.model.viewMode === "gallery"
                       ? gallery.folderDropHover
                       : columnView.folderDropHover }
            // Stand down while a folder row inside a view is the
            // hovered drop target: overlapping DropAreas would
            // otherwise both accept and transfer twice.
            enabled: root.model.specialMode.length === 0
                     && root.model.tagFilter.length === 0
                     && !root.model.inArchive
                     && visibleHover() === 0
            function reprobe() {
                if (!containsDrag || !dragEvent) return
                dropAction = root.dropHandler
                    ? root.dropHandler("probe", dragEvent,
                                       root.model.path, root.model) : ""
                if (dropAction.length > 0)
                    dragEvent.accept(dropAction === "move"
                                     ? Qt.MoveAction : Qt.CopyAction)
                else dragEvent.accepted = false }
            onEnabledChanged: reprobe()
            onEntered: drag => { dragEvent = drag; reprobe() }
            onPositionChanged: drag => { dragEvent = drag; reprobe() }
            onExited: { dropAction = ""; dragEvent = null }
            onDropped: drop => {
                if (root.springLoader) root.springLoader.commit()
                const a = root.dropHandler
                    ? root.dropHandler("drop", drop, root.model.path,
                                       root.model) : ""
                dropAction = ""; dragEvent = null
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
                // batch702 F10: liquid-glass capsule (Clear truly
                // clear, wallpaper colour carries it), not a flat
                // solid sticker; label stays literal PlainText.
                GlassCapsule { anchors.top: parent.top
                    anchors.topMargin: 12
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(dropLabel.implicitWidth + 28,
                                    parent.width - 32)
                    height: 30
                    Text { id: dropLabel; anchors.centerIn: parent
                        textFormat: Text.PlainText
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
    // batch702 F10/F4: inset ring matching the pane corners,
    // below the drop highlight's label layer, stronger on
    // keyboard focus so Tab position is visible.
    Rectangle { anchors.fill: parent; anchors.margins: 1
        radius: Theme.radiusCard
        color: "transparent"
        visible: root.dual || root.activeFocus; z: 19
        border.width: root.activeFocus ? 2 : (root.active ? 2 : 1)
        border.color: root.active || root.activeFocus
                      ? Theme.focusRing : Theme.hairline }
}
