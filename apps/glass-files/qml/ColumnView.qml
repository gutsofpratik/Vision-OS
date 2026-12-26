import QtQuick
import GlassUI
import GlassFiles
// Column (Miller) view: click a folder to open the next column,
// click a file for a preview column with tag editing. Double-click
// navigates/opens for real. Root column follows root.model.path; drilling
// down does not change it until you double-click.
Item {
    id: root
    property var columns: []
    property var selections: []
    property string rootPath: ""
    property string previewPath: ""
    property var preview: null
    property var previewTags: []
    property int refreshTick: 0
    // Dual pane: renders the pane model it is given (see FileList).
    property var model: Files
    property string paneId: ""
    property bool paneActive: true
    property var dropHandler: null
    // Main's SpringLoader (see SpringLoader.qml). Columns spring
    // by selecting the folder -- the next Miller column opens,
    // the root does not move.
    property var springLoader: null
    signal paneActivated()
    // batch962 F4: Columns had no context/background/middle grammar.
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal middleRequested(string path, bool isDir)
    signal newFolderRequested()
    readonly property bool mirrored:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.enabled: mirrored
    LayoutMirroring.childrenInherit: true
    activeFocusOnTab: true
    property var pendingCollapse: null
    property var pendingToggle: null
    property var dragMimeCache: ({})
    readonly property var entriesCache: ({})
    property string typeAheadBuffer: ""
    property double typeAheadAt: 0
    Timer { id: collapseTimer; interval: 250
        onTriggered: {
            if (root.pendingCollapse) {
                const pc = root.pendingCollapse
                root.pendingCollapse = null
                root.select(pc.col, pc.entry, 0, pc.index) } } }
    // A folder DropArea sits inside the pane/column DropAreas;
    // while it is hovered the outer areas must stand down or the
    // batch962 F5: extend/page/type-ahead inside the active column.
    function extendSelection(dir) {
        const list = entries(columns[activeColumn], refreshTick)
        if (list.length === 0) return
        let at = anchorIndex >= 0 ? anchorIndex : 0
        // current end = farthest selected index from anchor
        let cur = at
        for (let i = 0; i < list.length; ++i)
            if (multiPaths.indexOf(list[i].path) >= 0
                    && Math.abs(i - at) >= Math.abs(cur - at)) cur = i
        const next = Math.max(0, Math.min(list.length - 1, cur + dir))
        select(activeColumn, list[next], Qt.ShiftModifier, next)
        revealSelection(activeColumn, next)
    }
    function jumpSelection(kind) {
        const list = entries(columns[activeColumn], refreshTick)
        if (list.length === 0) return
        let at = 0
        for (let i = 0; i < list.length; ++i)
            if (list[i].path === selections[activeColumn]) at = i
        const next = kind === "home" ? 0
            : kind === "end" ? list.length - 1
            : kind === "pageup" ? Math.max(0, at - 10)
            : Math.min(list.length - 1, at + 10)
        select(activeColumn, list[next], 0, next)
        revealSelection(activeColumn, next)
    }
    property string typeBuffer: ""
    property double typeAt: 0
    function typeAhead(ch) {
        const now = Date.now()
        typeBuffer = now - typeAt > 800 ? ch : typeBuffer + ch
        typeAt = now
        const list = entries(columns[activeColumn], refreshTick)
        let start = 0
        for (let i = 0; i < list.length; ++i)
            if (list[i].path === selections[activeColumn]) start = i + 1
        for (let k = 0; k < list.length; ++k) {
            const i = (start + k) % list.length
            const n = String(list[i].displayName || list[i].name || "")
            if (n.toLowerCase().indexOf(typeBuffer.toLowerCase()) === 0) {
                select(activeColumn, list[i], 0, i)
                revealSelection(activeColumn, i); return true }
        }
        return false
    }
    // drop fires twice (folder + pane folder) and the pane label
    // names the wrong destination.
    property int folderDropHover: 0
    property bool dragging: false
    // Multi-selection lives in one column (Finder grammar):
    // Cmd-click toggles, Shift-click ranges from the anchor,
    // plain click drills as before. Paths are reported to the
    // pane so Copy/Cut/Trash/status act on them like list rows.
    property var multiPaths: []
    property int activeColumn: 0
    property int anchorIndex: -1
    signal selectionChanged(var paths)
    // (context/background/new-folder signals declared at top)
    function emitSelection() { selectionChanged(multiPaths.slice()) }
    function selectAll() {
        const list = entries(columns[activeColumn], refreshTick)
        multiPaths = list.map(function(e) { return e.path })
        anchorIndex = 0
        for (let i = 0; i < list.length; ++i)
            if (list[i].path === selections[activeColumn])
                anchorIndex = i
        if (list.length > 0 && !selections[activeColumn])
            selections = selections.slice(0, activeColumn)
                .concat([list[0].path])
        columns = columns.slice(0, activeColumn + 1)
        previewPath = ""; preview = null; previewTags = []
        emitSelection()
    }
    function moveSelection(dir, extend) {
        const list = entries(columns[activeColumn], refreshTick)
        if (list.length === 0) return
        let at = -1
        for (let i = 0; i < list.length; ++i)
            if (list[i].path === selections[activeColumn]) at = i
        const next = Math.max(0, Math.min(list.length - 1,
            at < 0 ? (dir < 0 ? list.length - 1 : 0) : at + dir))
        if (extend) {
            if (anchorIndex < 0) anchorIndex = at < 0 ? next : at
            multiPaths = []
            for (let i = Math.min(anchorIndex, next);
                 i <= Math.max(anchorIndex, next); ++i)
                multiPaths.push(list[i].path)
            selections = selections.slice(0, activeColumn)
                .concat([list[next].path])
            columns = columns.slice(0, activeColumn + 1)
            previewPath = ""; preview = null; previewTags = []
            emitSelection()
        } else select(activeColumn, list[next], 0, next)
        revealSelection(activeColumn, next)
    }
    function jumpTo(index) {
        const list = entries(columns[activeColumn], refreshTick)
        if (list.length === 0) return
        const next = Math.max(0, Math.min(list.length - 1, index))
        select(activeColumn, list[next], 0, next)
        revealSelection(activeColumn, next)
    }
    function currentRow() {
        const list = entries(columns[activeColumn], refreshTick)
        for (let i = 0; i < list.length; ++i)
            if (list[i].path === selections[activeColumn]) return i
        return -1
    }
    function clearSelection(colIndex) {
        activeColumn = colIndex; multiPaths = []; anchorIndex = -1
        selections = selections.slice(0, colIndex).concat([""])
        columns = columns.slice(0, colIndex + 1)
        previewPath = ""; preview = null; previewTags = []
        emitSelection()
    }
    function openSelection(clickedPath) {
        const paths = multiPaths.indexOf(clickedPath) >= 0
            ? multiPaths.slice() : [clickedPath]
        for (let i = 0; i < paths.length; ++i)
            root.model.openPath(paths[i])
    }
    function refreshAndPrune() {
        refreshTick++
        let cols = columns.slice(), sels = selections.slice()
        for (let c = 0; c < cols.length; ++c) {
            const list = entries(cols[c], refreshTick)
            if (sels[c] && !list.some(function(e) {
                    return e.path === sels[c] })) {
                cols = cols.slice(0, c + 1)
                sels = sels.slice(0, c).concat([""])
                break } }
        columns = cols; selections = sels
        if (activeColumn >= columns.length)
            activeColumn = Math.max(0, columns.length - 1)
        const activeList = entries(columns[activeColumn], refreshTick)
        multiPaths = multiPaths.filter(function(p) {
            return activeList.some(function(e) { return e.path === p }) })
        if (previewPath.length > 0) {
            let found = null
            for (let c = 0; c < columns.length && !found; ++c) {
                const list = entries(columns[c], refreshTick)
                for (let i = 0; i < list.length; ++i)
                    if (list[i].path === previewPath) found = list[i] }
            if (found) {
                preview = found
                previewTags = root.model.tagsForPath(previewPath)
            } else {
                previewPath = ""; preview = null; previewTags = [] } }
        emitSelection()
    }
    function revealPreviewItem(item) {
        if (!item) return
        const pos = item.mapToItem(previewFlick.contentItem, 0, 0)
        if (pos.y < previewFlick.contentY)
            previewFlick.contentY = Math.max(0, pos.y - 8)
        else if (pos.y + item.height
                 > previewFlick.contentY + previewFlick.height)
            previewFlick.contentY = pos.y + item.height
                - previewFlick.height + 8
    }
    // Left/Right between Miller columns (also routed from the
    // window shortcuts, so no mouse click is needed first).
    function moveColumn(dir) {
        // Physical Left/Right; RTL mirrors the column order.
        const step = root.mirrored ? -dir : dir
        if (step < 0 && activeColumn > 0) {
            activeColumn--
            const sel = selections[activeColumn] || ""
            multiPaths = sel.length > 0 ? [sel] : []
            anchorIndex = currentRow()
            emitSelection()
            revealSelection(activeColumn, Math.max(0, anchorIndex))
        } else if (step > 0 && activeColumn + 1 < columns.length) {
            activeColumn++
            const sel = selections[activeColumn] || ""
            if (sel.length > 0) {
                multiPaths = [sel]; anchorIndex = currentRow()
                emitSelection()
                revealSelection(activeColumn, Math.max(0, anchorIndex))
            } else {
                const list = entries(columns[activeColumn], refreshTick)
                if (list.length > 0
                        && activeColumn + 1 >= columns.length
                        && previewPath.length === 0) {
                    select(activeColumn, list[0], 0, 0)
                    revealSelection(activeColumn, 0)
                } else {
                    // Empty folder column: focus enters it with
                    // no selection instead of refusing to move.
                    multiPaths = []; anchorIndex = -1
                    emitSelection()
                    revealSelection(activeColumn, 0) } }
        }
    }
    // Arrow-stepping used to move the selection below the
    // column ListView's fold (and Left to a column scrolled
    // off the left edge): scroll both into view, including
    // the child/preview column the selection just opened.
    function revealSelection(col, row) {
        const item = colRepeater.itemAt(col)
        if (item) {
            for (let i = 0; i < item.children.length; ++i) {
                const child = item.children[i]
                if (child.objectName === "columnList") {
                    child.positionViewAtIndex(row, ListView.Contain)
                    break
                }
            }
        }
        const left = col * 220
        const span = 220 + (previewPath.length > 0 ? 260
                      : columns.length > col + 1 ? 220 : 0)
        if (left < flick.contentX
                || (span > flick.width
                    && left + 220 > flick.contentX + flick.width))
            flick.contentX = Math.min(
                Math.max(0, flick.contentWidth - flick.width), left)
        else if (span <= flick.width
                 && left + span > flick.contentX + flick.width)
            flick.contentX = Math.min(
                Math.max(0, flick.contentWidth - flick.width),
                left + span - flick.width)
    }
    property bool dragForceCopy: false
    function dragMimeFor(path) {
        // Dragging a member of the multi-selection drags it all.
        const paths = multiPaths.indexOf(path) >= 0 ? multiPaths : [path]
        let urls = []
        for (let i = 0; i < paths.length; ++i)
            urls.push(model.fileUrl(paths[i]))
        return { "text/uri-list": urls.join("\r\n"),
                 "text/plain": paths.join("\n"),
                 "application/x-vision-files": paneId + "\n"
                     + (dragForceCopy ? "copy" : "auto") + "\n"
                     + urls.join("\n") }
    }
    function reset() {
        rootPath = root.model.path
        columns = [root.model.path]; selections = [""]
        multiPaths = []; activeColumn = 0; anchorIndex = -1
        previewPath = ""; preview = null; previewTags = []
        emitSelection()
    }
    function entries(path, tick) {
        // tick is a dependency only: bump it to re-read a column
        // after tags/filter/sort/hidden/external change without
        // losing the drill-down. Cached per tick so delegates do
        // not re-read directories (and reset scroll) on repaint.
        if (tick < 0) return []
        if (entriesCache._tick !== tick) {
            for (const k in entriesCache) delete entriesCache[k]
            entriesCache._tick = tick }
        if (entriesCache[path] === undefined)
            entriesCache[path] = root.model.entriesFor(path)
        return entriesCache[path]
    }
    function select(colIndex, entry, modifiers, rowIndex) {
        modifiers = modifiers || 0
        const cmd = (modifiers & (Qt.ControlModifier | Qt.MetaModifier)) !== 0
        const shift = (modifiers & Qt.ShiftModifier) !== 0
        if (cmd || shift) {
            const list = entries(columns[colIndex], refreshTick)
            const sameCol = colIndex === activeColumn
                && multiPaths.length > 0
            let next
            if (shift && sameCol && anchorIndex >= 0) {
                const range = []
                for (let i = Math.min(anchorIndex, rowIndex);
                     i <= Math.max(anchorIndex, rowIndex); ++i)
                    range.push(list[i].path)
                if (cmd && shift) {
                    next = multiPaths.slice()
                    for (let i = 0; i < range.length; ++i)
                        if (next.indexOf(range[i]) < 0)
                            next.push(range[i])
                } else next = range
            } else if (cmd && !shift && sameCol) {
                const at = multiPaths.indexOf(entry.path)
                next = multiPaths.slice()
                if (at >= 0) next.splice(at, 1)
                else next.push(entry.path)
                anchorIndex = rowIndex
            } else {
                // First Cmd/Shift-click in another column (or
                // with an empty selection) starts the selection
                // there instead of plain-drilling.
                next = [entry.path]; anchorIndex = rowIndex }
            activeColumn = colIndex; multiPaths = next
            if (next.length === 0)
                selections = selections.slice(0, colIndex).concat([""])
            else
                selections = selections.slice(0, colIndex)
                    .concat([entry.path])
            columns = columns.slice(0, colIndex + 1)
            previewPath = ""; preview = null; previewTags = []
            emitSelection()
            return
        }
        activeColumn = colIndex; anchorIndex = rowIndex
        multiPaths = [entry.path]
        selections = selections.slice(0, colIndex).concat([entry.path])
        if (entry.isDir) {
            columns = columns.slice(0, colIndex + 1).concat([entry.path])
            previewPath = ""; preview = null; previewTags = []
        } else {
            columns = columns.slice(0, colIndex + 1)
            previewPath = entry.path; preview = entry
            previewTags = root.model.tagsForPath(entry.path)
        }
        emitSelection()
    }
    Keys.onPressed: event => {
        const shift = (event.modifiers & Qt.ShiftModifier) !== 0
        if (event.key === Qt.Key_Down) {
            moveSelection(1, shift); event.accepted = true }
        else if (event.key === Qt.Key_Up) {
            moveSelection(-1, shift); event.accepted = true }
        else if (event.key === Qt.Key_Left) {
            moveColumn(-1); event.accepted = true }
        else if (event.key === Qt.Key_Right) {
            moveColumn(1); event.accepted = true }
        else if (event.key === Qt.Key_Home) {
            jumpTo(0); event.accepted = true }
        else if (event.key === Qt.Key_End) {
            jumpTo(entries(columns[activeColumn],
                           refreshTick).length - 1)
            event.accepted = true }
        else if (event.key === Qt.Key_PageUp) {
            jumpTo(currentRow() - 10); event.accepted = true }
        else if (event.key === Qt.Key_PageDown) {
            jumpTo(currentRow() + 10); event.accepted = true }
        else if (event.key === Qt.Key_Escape
                 && multiPaths.length > 0) {
            clearSelection(activeColumn); event.accepted = true }
        else if ((event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter)
                   && multiPaths.length > 0) {
            // batch702 F3: Return opens the whole selection.
            for (let i = 0; i < multiPaths.length; ++i)
                root.model.openPath(multiPaths[i])
            event.accepted = true
        }
        else if (event.text.length === 1
                 && !(event.modifiers & (Qt.ControlModifier
                        | Qt.MetaModifier | Qt.AltModifier))) {
            const now = Date.now()
            typeAheadBuffer = (now - typeAheadAt > 900
                ? event.text : typeAheadBuffer + event.text)
                .toLowerCase()
            typeAheadAt = now
            const list = entries(columns[activeColumn], refreshTick)
            const from = Math.max(0, currentRow())
            for (let k = 0; k < list.length; ++k) {
                const i = (from + (typeAheadBuffer.length === 1
                           ? k + 1 : k)) % list.length
                if ((list[i].displayName || list[i].name)
                        .toLowerCase()
                        .indexOf(typeAheadBuffer) === 0) {
                    select(activeColumn, list[i], 0, i)
                    revealSelection(activeColumn, i)
                    break } }
            event.accepted = true }
    }
    Component.onCompleted: reset()
    // The pane model is bound after creation (default is the Files
    // singleton at Home): without this the root column stayed on
    // Home whatever folder the pane was showing (real click test:
    // Documents title, Home folders in column view).
    onModelChanged: reset()
    onVisibleChanged: if (visible && model && rootPath !== model.path) reset()
    Connections { target: root.model as QtObject
        function onPathChanged() {
            if (root.model.path !== root.rootPath) root.reset()
            else root.refreshAndPrune() }
        function onTagsChanged() { root.refreshAndPrune() }
        function onFilterChanged() { root.refreshAndPrune() }
        function onSortChanged() { root.refreshAndPrune() }
        function onShowHiddenChanged() { root.refreshAndPrune() }
        function onGroupChanged() { root.refreshAndPrune() }
        function onEntriesReordered() { root.refreshAndPrune() } }
    // batch702 F10: horizontal column scroll drives the
    // toolbar scroll-edge frost like every other view.
    readonly property bool scrolledTop: flick.contentX > 2
    // batch702 F6/F1: background right-click (empty column
    // space / right of the columns), pane activates on press.
    MouseArea { anchors.fill: parent; z: -1
        acceptedButtons: Qt.RightButton
        onPressed: root.paneActivated()
        onClicked: mouse => {
            const p = root.mapToItem(null, mouse.x, mouse.y)
            root.backgroundContext(p.x, p.y) } }
    Flickable { id: flick; anchors.fill: parent; clip: true
        interactive: !root.dragging
        contentWidth: row.implicitWidth; contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        function scrollToEnd() {
            if (contentX + width >= contentWidth - 1) return
            const target = Math.max(0, contentWidth - width)
            if (Theme.reduceMotion) { contentX = target; return }
            scrollAnim.from = contentX; scrollAnim.to = target
            scrollAnim.restart() }
        NumberAnimation { id: scrollAnim; target: flick
            property: "contentX"; duration: Theme.springMs
            easing.type: Easing.OutCubic }
        Connections { target: root
            property int prevCount: 1
            function onColumnsChanged() {
                const grew = root.columns.length > prevCount
                prevCount = root.columns.length
                if (grew) Qt.callLater(flick.scrollToEnd)
            }
            function onPreviewPathChanged() {
                if (root.previewPath.length > 0)
                    Qt.callLater(flick.scrollToEnd) } }
        Row { id: row; height: flick.height
            Repeater { id: colRepeater; model: root.columns
                delegate: Rectangle { id: column
                    required property int index
                    required property string modelData
                    property int colIndex: column.index
                    property string colPath: column.modelData
                    width: 220; height: row.height; color: "transparent"
                    Rectangle { anchors.right: parent.right; width: 1
                                height: parent.height; color: Theme.separator }
                    DropArea { id: columnDrop; anchors.fill: parent
                        keys: ["text/uri-list"]
                        enabled: root.folderDropHover === 0
                        property string dropAction: ""
                        onExited: dropAction = ""
                        onEntered: drag => {
                            const a = root.dropHandler
                                ? root.dropHandler("probe", drag,
                                                   column.colPath, root.model)
                                : ""
                            columnDrop.dropAction = a
                            if (a.length > 0)
                                drag.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                            else drag.accepted = false }
                        onDropped: drop => {
                            columnDrop.dropAction = ""
                            const a = root.dropHandler
                                ? root.dropHandler("drop", drop,
                                                   column.colPath, root.model)
                                : ""
                            if (a.length > 0)
                                drop.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                            else drop.accepted = false }
                        Rectangle { anchors.fill: parent
                            anchors.margins: 4; radius: Theme.radiusCard
                            color: "transparent"; border.width: 2
                            border.color: Theme.focusRing
                            visible: columnDrop.containsDrag
                                     && columnDrop.dropAction.length > 0
                            Rectangle { anchors.top: parent.top
                                anchors.topMargin: 8
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: Math.min(columnDropLabel.implicitWidth + 24,
                                                parent.width - 16)
                                height: 28; radius: height / 2
                                color: Theme.panelColor; border.width: 1
                                border.color: Theme.hairline
                                Text { id: columnDropLabel
                                    anchors.centerIn: parent
                                    width: Math.min(implicitWidth,
                                                    parent.parent.width - 40)
                                    elide: Text.ElideMiddle
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: Theme.subhead
                                    font.weight: Font.DemiBold
                                    text: (columnDrop.dropAction === "copy"
                                           ? qsTr("Copy to %1")
                                           : qsTr("Move to %1"))
                                        .arg(column.colPath.split("/")
                                             .filter(function(x) {
                                                 return x.length > 0 })
                                             .pop() || "/") } } } }
                    MouseArea { anchors.fill: parent; z: 5
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        propagateComposedEvents: true
                        onPressed: mouse => {
                            const rowsBottom = 8 + list.count
                                * Theme.sidebarRow - list.contentY
                            if (mouse.y <= rowsBottom)
                                mouse.accepted = false }
                        onClicked: mouse => {
                            root.paneActivated()
                            root.forceActiveFocus()
                            if (mouse.button === Qt.RightButton) {
                                const pt = mapToItem(null, mouse.x,
                                                     mouse.y)
                                root.backgroundContext(pt.x, pt.y)
                            } else root.clearSelection(column.colIndex) } }
                    ListView { id: list; objectName: "columnList"
                        anchors.fill: parent
                        anchors.margins: 8; clip: true
                        Accessible.role: Accessible.List
                        Accessible.name: qsTr("Column %1, %2")
                            .arg(column.colIndex + 1).arg(column.colPath)
                        Accessible.description: qsTr("%1 items")
                            .arg(list.count)
                        property real savedY: 0
                        property string savedForPath: ""
                        property bool restoringY: false
                        onContentYChanged: if (!restoringY) savedY = contentY
                        onModelChanged: {
                            if (savedForPath !== column.colPath) {
                                savedForPath = column.colPath; savedY = 0 }
                            restoringY = true
                            contentY = Math.max(0, Math.min(savedY,
                                Math.max(0, contentHeight - height)))
                            restoringY = false }
                        model: root.entries(column.colPath, root.refreshTick)
                        delegate: Rectangle { id: entryRow
                            LayoutMirroring.enabled:
                                Qt.application.layoutDirection
                                    === Qt.RightToLeft
                            required property var modelData
                            required property int index
                            width: list.width; height: Theme.sidebarRow
                            radius: Theme.radiusRow
                            activeFocusOnTab: true
                            readonly property bool isMulti:
                                column.colIndex === root.activeColumn
                                && root.multiPaths.indexOf(
                                       entryRow.modelData.path) >= 0
                            // Ancestor path is grey; only the
                            // active column paints accent.
                            readonly property bool isAncestor:
                                column.colIndex < root.activeColumn
                                && root.selections[column.colIndex]
                                   === entryRow.modelData.path
                            color: entryRow.isMulti
                                   ? (root.paneActive
                                      ? (area.pressed || area.containsMouse
                                         ? Qt.rgba(Theme.accent.r,
                                                   Theme.accent.g,
                                                   Theme.accent.b, 0.38)
                                         : Theme.selection)
                                      : Theme.sidebarSelection)
                                   : entryRow.isAncestor
                                     ? Theme.sidebarSelection
                                     : area.pressed
                                       ? Theme.sidebarSelection
                                       : (area.containsMouse ? Theme.hover
                                                             : "transparent")
                            activeFocusOnTab:
                                root.selections[column.colIndex]
                                    === entryRow.modelData.path
                                || (column.colIndex === root.activeColumn
                                    && entryRow.index === 0
                                    && root.multiPaths.length === 0)
                            Keys.onSpacePressed: root.select(
                                column.colIndex, entryRow.modelData,
                                0, entryRow.index)
                            Keys.onReturnPressed:
                                root.model.openPath(entryRow.modelData.path)
                            Keys.onEnterPressed:
                                root.model.openPath(entryRow.modelData.path)
                            Accessible.role: Accessible.ListItem
                            Accessible.name: entryRow.modelData.displayName || entryRow.modelData.name
                            Accessible.description:
                                [entryRow.modelData.kind || "",
                                 entryRow.modelData.size || "",
                                 entryRow.modelData.modified || "",
                                 (entryRow.modelData.tags || [])
                                     .join(", ")]
                                .filter(function(x) {
                                    return x.length > 0 }).join(", ")
                                + (root.multiPaths.length > 1
                                   ? qsTr(", %1 selected")
                                         .arg(root.multiPaths.length) : "")
                            Accessible.selected: entryRow.isMulti
                            Accessible.onPressAction: {
                                root.select(column.colIndex,
                                            entryRow.modelData,
                                            0, entryRow.index)
                                root.model.openPath(
                                    entryRow.modelData.path) }
                            Accessible.onShowMenuAction: {
                                if (!entryRow.isMulti)
                                    root.select(column.colIndex,
                                                entryRow.modelData,
                                                0, entryRow.index)
                                const pt = entryRow.mapToItem(
                                    null, entryRow.width / 2,
                                    entryRow.height / 2)
                                root.contextRequested(entryRow.index,
                                                      pt.x, pt.y) }
                            Keys.onMenuPressed: {
                                const pt = entryRow.mapToItem(
                                    null, entryRow.width / 2,
                                    entryRow.height / 2)
                                root.contextRequested(entryRow.index,
                                                      pt.x, pt.y) }
                            border.width: folderDrop.containsDrag
                                          && folderDrop.dropAccepted
                                          ? 2 : entryRow.activeFocus ? 2 : 0
                            border.color: Theme.focusRing
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            opacity: dragHandler.active ? 0.55 : 1
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.fadeMs
                                easing.type: Easing.OutCubic } }
                            FileIcon { anchors.left: parent.left; anchors.leftMargin: 5
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: 20; height: 20
                                   name: entryRow.modelData.name
                                   suffix: entryRow.modelData.suffix || ""
                                   kind: entryRow.modelData.kind || ""
                                   isDir: entryRow.modelData.isDir
                                   iconSource: entryRow.modelData.iconUrl || "" }
                            Text { id: nameText
                                   anchors.left: parent.left; anchors.leftMargin: 31
                                   anchors.right: dots.left; anchors.rightMargin: dots.width > 0 ? 6 : 0
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: entryRow.modelData.displayName || entryRow.modelData.name
                                   textFormat: Text.PlainText
                                   color: Theme.text; elide: Text.ElideRight
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            GlassTooltip {
                                text: entryRow.modelData.displayName
                                      || entryRow.modelData.name
                                shown: area.containsMouse
                                       && nameText.truncated }
                            TagDots { id: dots
                                      anchors.right: chevron.left
                                      anchors.rightMargin:
                                          dots.width > 0 ? 4 : 0
                                      anchors.verticalCenter: parent.verticalCenter
                                      selected:
                                          root.selections[column.colIndex]
                                              === entryRow.modelData.path
                                          && root.paneActive
                                      tags: entryRow.modelData.tags }
                            GlassIcon { id: chevron; anchors.right: parent.right
                                   anchors.rightMargin: 8
                                   anchors.verticalCenter: parent.verticalCenter
                                   visible: entryRow.modelData.isDir
                                   // No reserve for files: name/tag
                                   // dots used to stop 20px short.
                                   name: "chevron-right"
                                   rotation: root.mirrored ? 180 : 0
                                   width: visible ? 12 : 0; height: 12
                                   color: Theme.muted }
                            MouseArea { id: area; anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton
                                    | Qt.RightButton | Qt.MiddleButton
                                onPressed: mouse => {
                                    root.paneActivated()
                                    if (mouse.button === Qt.RightButton) {
                                        // Finder: right-click selects
                                        // an unselected item, keeps a
                                        // multi-selection it is part of.
                                        if (root.multiPaths.indexOf(
                                                entryRow.modelData.path) < 0)
                                            root.select(column.colIndex,
                                                        entryRow.modelData,
                                                        0, entryRow.index)
                                        return
                                    }
                                    root.forceActiveFocus()
                                    entryRow.forceActiveFocus()
                                    if (mouse.button !== Qt.LeftButton)
                                        return
                                    root.dragForceCopy =
                                        (mouse.modifiers
                                         & Qt.AltModifier) !== 0
                                    const cmd = (mouse.modifiers
                                        & (Qt.ControlModifier
                                           | Qt.MetaModifier)) !== 0
                                    const plain = !cmd
                                        && !(mouse.modifiers
                                             & Qt.ShiftModifier)
                                    if (mouse.button
                                            === Qt.RightButton) {
                                        if (!entryRow.isMulti)
                                            root.select(
                                                column.colIndex,
                                                entryRow.modelData,
                                                0, entryRow.index)
                                        return }
                                    collapseTimer.stop()
                                    if (plain && entryRow.isMulti
                                            && root.multiPaths.length > 1) {
                                        root.pendingCollapse = {
                                            col: column.colIndex,
                                            entry: entryRow.modelData,
                                            index: entryRow.index,
                                            path: entryRow.modelData.path }
                                        root.pendingToggle = null
                                    } else if (cmd && entryRow.isMulti) {
                                        root.pendingToggle = {
                                            col: column.colIndex,
                                            entry: entryRow.modelData,
                                            index: entryRow.index,
                                            path: entryRow.modelData.path }
                                        root.pendingCollapse = null
                                    } else {
                                        root.pendingCollapse = null
                                        root.pendingToggle = null
                                        root.select(column.colIndex,
                                                    entryRow.modelData,
                                                    mouse.modifiers,
                                                    entryRow.index) }
                                    root.dragMimeCache = root.dragMimeFor(
                                        entryRow.modelData.path) }
                                onPositionChanged: mouse => {
                                    if (!pressed) return
                                    const alt = (mouse.modifiers
                                        & Qt.AltModifier) !== 0
                                    if (alt !== root.dragForceCopy) {
                                        root.dragForceCopy = alt
                                        root.dragMimeCache =
                                            root.dragMimeFor(
                                                entryRow.modelData.path) } }
                                onReleased: mouse => {
                                    if (mouse.button
                                            !== Qt.LeftButton
                                        || root.dragging) return
                                    if (root.pendingToggle
                                            && root.pendingToggle.path
                                               === entryRow.modelData.path) {
                                        const pt = root.pendingToggle
                                        root.pendingToggle = null
                                        root.select(pt.col, pt.entry,
                                                    Qt.ControlModifier,
                                                    pt.index)
                                    } else if (root.pendingCollapse
                                            && root.pendingCollapse.path
                                               === entryRow.modelData.path)
                                        collapseTimer.restart() }
                                onCanceled: {
                                    root.pendingCollapse = null
                                    root.pendingToggle = null
                                    collapseTimer.stop() }
                                onClicked: mouse => {
                                    if (mouse.button
                                            === Qt.MiddleButton)
                                        root.middleRequested(
                                            entryRow.modelData.path,
                                            entryRow.modelData.isDir)
                                    else if (mouse.button
                                            === Qt.RightButton) {
                                        const pt = mapToItem(
                                            null, mouse.x, mouse.y)
                                        root.contextRequested(
                                            entryRow.index, pt.x, pt.y) } }
                                onDoubleClicked: mouse => {
                                    collapseTimer.stop()
                                    root.pendingCollapse = null
                                    if (mouse.button !== Qt.LeftButton)
                                        return
                                    if (mouse.modifiers
                                            & (Qt.ControlModifier
                                               | Qt.MetaModifier
                                               | Qt.ShiftModifier))
                                        return
                                    root.openSelection(
                                        entryRow.modelData.path) } }
                            DragHandler { id: dragHandler; target: null
                                acceptedButtons: Qt.LeftButton
                                dragThreshold: 10
                                grabPermissions:
                                    PointerHandler.CanTakeOverFromItems
                                    | PointerHandler.CanTakeOverFromHandlersOfDifferentType
                                Component.onDestruction:
                                    if (active) root.dragging = false
                                onActiveChanged: {
                                    root.dragging = active
                                    if (active) {
                                        root.paneActivated()
                                        root.pendingCollapse = null
                                        root.pendingToggle = null
                                        collapseTimer.stop()
                                        root.dragMimeCache =
                                            root.dragMimeFor(
                                                entryRow.modelData.path) }
                                    else root.dragging = false } }
                            Drag.active: dragHandler.active
                            Drag.dragType: Drag.Automatic
                            Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
                            Drag.proposedAction: root.dragForceCopy
                                ? Qt.CopyAction : Qt.MoveAction
                            Drag.keys: ["text/uri-list",
                                        "application/x-vision-files"]
                            Drag.mimeData: root.dragMimeCache
                            Drag.hotSpot.x: width / 2
                            Drag.hotSpot.y: height / 2
                            DropArea { id: folderDrop; anchors.fill: parent
                                enabled: entryRow.modelData.isDir
                                keys: ["text/uri-list"]
                                // Hover released on exit/drop/
                                // destruction (see FileList).
                                property bool hoverCounted: false
                                property bool dropAccepted: false
                                function endHover() {
                                    if (hoverCounted) {
                                        hoverCounted = false
                                        root.folderDropHover = Math.max(
                                            0, root.folderDropHover - 1) } }
                                Component.onDestruction: {
                                    endHover()
                                    if (root.springLoader)
                                        root.springLoader.disarm(
                                            entryRow.modelData.path,
                                            root.model) }
                                onExited: {
                                    dropAccepted = false
                                    endHover()
                                    if (root.springLoader)
                                        root.springLoader.disarm(
                                            entryRow.modelData.path,
                                            root.model) }
                                onEntered: drag => {
                                    const a = root.dropHandler
                                        ? root.dropHandler("probe", drag,
                                              entryRow.modelData.path,
                                              root.model) : ""
                                    if (a.length > 0) {
                                        dropAccepted = true
                                        if (!hoverCounted) {
                                            hoverCounted = true
                                            root.folderDropHover++ }
                                        drag.accept(a === "move"
                                            ? Qt.MoveAction : Qt.CopyAction)
                                        // Spring: open the next
                                        // column, unless it is
                                        // already open.
                                        if (root.springLoader
                                                && root.selections[
                                                       column.colIndex]
                                                   !== entryRow
                                                       .modelData.path)
                                            root.springLoader.arm(
                                                entryRow.modelData.path,
                                                root.model,
                                                function() {
                                                    root.select(
                                                        column.colIndex,
                                                        entryRow.modelData,
                                                        0, entryRow.index)
                                                }, folderDrop)
                                    } else {
                                        dropAccepted = false
                                        drag.accepted = false } }
                                onDropped: drop => {
                                    dropAccepted = false
                                    endHover()
                                    if (root.springLoader)
                                        root.springLoader.commit()
                                    const a = root.dropHandler
                                        ? root.dropHandler("drop", drop,
                                              entryRow.modelData.path,
                                              root.model) : ""
                                    if (a.length > 0)
                                        drop.accept(a === "move"
                                            ? Qt.MoveAction : Qt.CopyAction)
                                    else drop.accepted = false } }
                            SpringProgress {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 3
                                loader: root.springLoader
                                surface: folderDrop
                                paneActive: root.paneActive
                                label: entryRow.modelData.displayName
                                       || entryRow.modelData.name } } }
                    GlassScrollBar { target: list; z: 6
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom }
                    MouseArea { anchors.fill: parent; z: -1
                        acceptedButtons: Qt.RightButton
                        onPressed: root.paneActivated()
                        onClicked: mouse => {
                            const p = mapToItem(null, mouse.x, mouse.y)
                            root.backgroundContext(p.x, p.y) } }
                    Text { anchors.centerIn: parent; visible: list.count === 0
                           text: root.model.filter.length > 0
                                 ? qsTr("No matches") : qsTr("Empty")
                           textFormat: Text.PlainText
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.subhead } } }
            // Preview column
            Rectangle { visible: root.previewPath.length > 0
                        width: visible ? 260 : 0; height: row.height
                        color: "transparent"
                        Accessible.role: Accessible.Grouping
                        Accessible.name: root.preview !== null
                            ? root.preview.name : ""
                        MouseArea { anchors.fill: parent; z: 5
                            acceptedButtons: Qt.RightButton
                            onClicked: mouse => {
                                const pt = mapToItem(null, mouse.x,
                                                     mouse.y)
                                root.contextRequested(-1, pt.x, pt.y) } }
                Flickable { id: previewFlick
                            anchors.fill: parent; clip: true
                            contentWidth: width
                            contentHeight: previewCol.implicitHeight + 40
                Column { id: previewCol
                    x: 20; y: 20; width: parent.width - 40; spacing: 10
                    Item { width: parent.width; height: 150
                        Rectangle { anchors.centerIn: parent
                                // Painted size from the source
                                // aspect (sizing by paintedWidth
                                // of an image filling this rect
                                // would be circular).
                                readonly property real fitScale:
                                    previewImg.implicitWidth > 0
                                    && previewImg.implicitHeight > 0
                                    ? Math.min(parent.width
                                               / previewImg.implicitWidth,
                                               parent.height
                                               / previewImg.implicitHeight)
                                    : 0
                                width: previewImg.implicitWidth * fitScale
                                height: previewImg.implicitHeight * fitScale
                                radius: Theme.radiusMedia; clip: true
                                color: "transparent"
                                border.width: 1
                                border.color: Theme.hairline
                                visible: previewImg.visible
                                         && previewImg.status === Image.Ready
                            Image { id: previewImg; anchors.fill: parent
                                visible: root.preview !== null
                                         && root.preview.isImage
                                         && !root.model.isArchiveEntryPath(root.previewPath)
                                source: visible ? root.model.fileUrl(root.previewPath) : ""
                                asynchronous: true; cache: true
                                fillMode: Image.PreserveAspectFit
                                sourceSize.width: 464; sourceSize.height: 300 } }
                        FileIcon { anchors.centerIn: parent
                               visible: root.preview === null
                                        || !root.preview.isImage
                                        || root.model.isArchiveEntryPath(root.previewPath)
                                        || previewImg.status === Image.Error
                                        || previewImg.status === Image.Loading
                               width: 96; height: 96
                               name: root.preview !== null ? root.preview.name : ""
                               suffix: root.preview !== null ? (root.preview.suffix || "") : ""
                               kind: root.preview !== null ? (root.preview.kind || "") : ""
                               isDir: false
                               iconSource: root.preview !== null
                                   ? (root.preview.iconUrl || "") : "" } }
                    Text { id: previewName; width: parent.width
                           text: root.preview !== null ? root.preview.name : ""
                           textFormat: Text.PlainText
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                           wrapMode: Text.Wrap; maximumLineCount: 3
                           elide: Text.ElideMiddle
                           MouseArea { id: previewNameHover
                               anchors.fill: parent; hoverEnabled: true
                               acceptedButtons: Qt.NoButton }
                           GlassTooltip {
                               text: root.preview !== null
                                     ? root.preview.name : ""
                               shown: previewNameHover.containsMouse
                                      && previewName.truncated } }
                    Text { width: parent.width
                           text: root.preview !== null
                                 ? ((root.preview.kind || "").length > 0
                                    ? root.preview.kind + " · " : "")
                                   + root.preview.size + " · "
                                   + root.preview.modified
                                 : ""
                           textFormat: Text.PlainText
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; wrapMode: Text.Wrap }
                    TagDots { tags: root.previewTags
                              maxWidth: parent.width }
                    Flow { visible: !root.model.isArchiveEntryPath(root.previewPath)
                                    && root.previewTags.length > 0
                           width: parent.width; spacing: 6
                        Repeater { model: root.previewTags
                            delegate: Rectangle { id: chip
                                required property string modelData
                                width: Math.min(chipText.implicitWidth + 34, 220)
                                height: 24
                                radius: height / 2
                                activeFocusOnTab: true
                                function remove(restoreFocus) {
                                    root.model.setTagsForPath(
                                        root.previewPath,
                                        root.previewTags.filter(
                                            function(t) {
                                                return t !== chip.modelData }))
                                    if (restoreFocus)
                                        newTag.forceActiveFocus() }
                                Keys.onSpacePressed: remove(true)
                                Keys.onReturnPressed: remove(true)
                                Keys.onEnterPressed: remove(true)
                                Keys.onDeletePressed: remove(true)
                                onActiveFocusChanged:
                                    if (chip.activeFocus)
                                        root.revealPreviewItem(chip)
                                color: chipArea.pressed ? Theme.selection
                                     : chipHover.containsMouse
                                       ? Theme.capsuleHover : Theme.capsule
                                Behavior on color { ColorAnimation {
                                    duration: Theme.hoverMs } }
                                border.color: chip.activeFocus
                                              ? Theme.focusRing : Theme.hairline
                                border.width: chip.activeFocus ? 2 : 1
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Remove tag %1")
                                                      .arg(chip.modelData)
                                Accessible.onPressAction: remove(true)
                                Text { id: chipText; anchors.left: parent.left
                                       anchors.right: parent.right
                                       anchors.rightMargin: 22
                                       elide: Text.ElideRight
                                       anchors.leftMargin: 10
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: chip.modelData
                                       textFormat: Text.PlainText
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.subhead }
                                GlassIcon { anchors.right: parent.right
                                       anchors.rightMargin: 7
                                       anchors.verticalCenter: parent.verticalCenter
                                       name: "x"; width: 10; height: 10
                                       color: chipArea.containsMouse
                                              ? Theme.text : Theme.muted }
                                MouseArea { id: chipHover
                                    anchors.fill: parent; hoverEnabled: true
                                    acceptedButtons: Qt.NoButton }
                                MouseArea { id: chipArea
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: 24; hoverEnabled: true
                                    onClicked: chip.remove(false) } } } }
                    Row { visible: !root.model.isArchiveEntryPath(root.previewPath)
                          spacing: 8
                        GlassTextField { id: newTag; width: 150
                                         placeholder: qsTr("Add a tag")
                                         onActiveFocusChanged:
                                             if (activeFocus)
                                                 root.revealPreviewItem(newTag)
                                         onAccepted: addTagButton.clicked() }
                        GlassButton { id: addTagButton; label: qsTr("Add")
                            onActiveFocusChanged:
                                if (activeFocus)
                                    root.revealPreviewItem(addTagButton)
                            enabled: newTag.text.trim().length > 0
                            onClicked: {
                                if (newTag.text.trim().length === 0) return
                                root.model.setTagsForPath(root.previewPath,
                                    root.previewTags.concat([newTag.text.trim()]))
                                newTag.text = ""
                            } } }
                    GlassButton { id: openButton
                                  label: qsTr("Open"); primary: true
                                  onActiveFocusChanged:
                                      if (activeFocus)
                                          root.revealPreviewItem(openButton)
                                  onClicked: root.model.openPath(root.previewPath) } } }
                GlassScrollBar { target: previewFlick; z: 6
                    anchors.right: parent.right; anchors.top: parent.top
                    anchors.bottom: parent.bottom } } } }

    Rectangle { id: hThumb; z: 10; height: 7; radius: height / 2
        anchors.bottom: parent.bottom; anchors.bottomMargin: 3
        visible: flick.contentWidth > flick.width + 1
        width: visible ? Math.max(36, flick.width * flick.width
                                  / flick.contentWidth) : 0
        x: visible && flick.contentWidth > flick.width
           ? (flick.width - width) * flick.contentX
             / (flick.contentWidth - flick.width) : 0
        color: Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b, 0.42)
        MouseArea { anchors.fill: parent; anchors.margins: -4
            property real startX: 0; property real startContentX: 0
            onPressed: mouse => { startX = mouse.x
                                  startContentX = flick.contentX }
            onPositionChanged: mouse => {
                if (!pressed) return
                const span = flick.width - hThumb.width
                if (span <= 0) return
                flick.contentX = Math.max(0, Math.min(
                    flick.contentWidth - flick.width,
                    startContentX + (mouse.x - startX)
                        * (flick.contentWidth - flick.width) / span)) } } }
}
