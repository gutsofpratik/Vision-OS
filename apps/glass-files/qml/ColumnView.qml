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
    // A folder DropArea sits inside the pane/column DropAreas;
    // while it is hovered the outer areas must stand down or the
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
    // batch702 F6: context grammar is view-independent.
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal newFolderRequested()
    function emitSelection() { selectionChanged(multiPaths.slice()) }
    function selectAll() {
        const list = entries(columns[activeColumn], refreshTick)
        multiPaths = list.map(function(e) { return e.path })
        previewPath = ""; preview = null; previewTags = []
        emitSelection()
    }
    function moveSelection(dir) {
        const list = entries(columns[activeColumn], refreshTick)
        if (list.length === 0) return
        let at = -1
        for (let i = 0; i < list.length; ++i)
            if (list[i].path === selections[activeColumn]) at = i
        const next = Math.max(0, Math.min(list.length - 1,
                                          at < 0 ? 0 : at + dir))
        select(activeColumn, list[next], 0, next)
        revealSelection(activeColumn, next)
    }
    // Left/Right between Miller columns (also routed from the
    // window shortcuts, so no mouse click is needed first).
    function moveColumn(dir) {
        if (dir < 0 && activeColumn > 0) {
            activeColumn--
            const list = entries(columns[activeColumn], refreshTick)
            for (let i = 0; i < list.length; ++i)
                if (list[i].path === selections[activeColumn]) {
                    select(activeColumn, list[i], 0, i)
                    revealSelection(activeColumn, i)
                }
        } else if (dir > 0 && activeColumn + 1 < columns.length) {
            const list = entries(columns[activeColumn + 1],
                                 refreshTick)
            if (list.length > 0) {
                select(activeColumn + 1, list[0], 0, 0)
                revealSelection(activeColumn, 0)
            }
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
        const left = col * 240
        const span = (columns.length > col + 1
                      || previewPath.length > 0) ? 480 : 240
        if (left < flick.contentX
                || (span > flick.width
                    && left + 240 > flick.contentX + flick.width))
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
        // tick is a dependency only: bump it to re-read a column after
        // tags/filter change without losing the drill-down.
        return tick >= 0 ? root.model.entriesFor(path) : []
    }
    function select(colIndex, entry, modifiers, rowIndex) {
        modifiers = modifiers || 0
        const cmd = (modifiers & (Qt.ControlModifier | Qt.MetaModifier)) !== 0
        const shift = (modifiers & Qt.ShiftModifier) !== 0
        if ((cmd || shift) && colIndex === activeColumn
                && multiPaths.length > 0) {
            const list = entries(columns[colIndex], refreshTick)
            if (shift && anchorIndex >= 0) {
                multiPaths = []
                for (let i = Math.min(anchorIndex, rowIndex);
                     i <= Math.max(anchorIndex, rowIndex); ++i)
                    multiPaths.push(list[i].path)
            } else if (cmd) {
                const at = multiPaths.indexOf(entry.path)
                let next = multiPaths.slice()
                if (at >= 0) next.splice(at, 1); else next.push(entry.path)
                multiPaths = next; anchorIndex = rowIndex
            }
            selections = selections.slice(0, colIndex).concat([entry.path])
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
        if (event.key === Qt.Key_Down) { moveSelection(1); event.accepted = true }
        else if (event.key === Qt.Key_Up) { moveSelection(-1); event.accepted = true }
        else if (event.key === Qt.Key_Left && activeColumn > 0) {
            moveColumn(-1); event.accepted = true
        } else if (event.key === Qt.Key_Right
                   && activeColumn + 1 < columns.length) {
            moveColumn(1); event.accepted = true
        } else if ((event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter)
                   && multiPaths.length > 0) {
            // batch702 F3: Return opens the whole selection.
            for (let i = 0; i < multiPaths.length; ++i)
                root.model.openPath(multiPaths[i])
            event.accepted = true
        }
    }
    Component.onCompleted: reset()
    // The pane model is bound after creation (default is the Files
    // singleton at Home): without this the root column stayed on
    // Home whatever folder the pane was showing (real click test:
    // Documents title, Home folders in column view).
    onModelChanged: reset()
    onVisibleChanged: if (visible && model && rootPath !== model.path) reset()
    Connections { target: root.model as QtObject
        function onPathChanged() { if (root.model.path !== root.rootPath) root.reset() }
        function onTagsChanged() {
            root.refreshTick++
            if (root.previewPath.length > 0)
                root.previewTags = root.model.tagsForPath(root.previewPath)
        }
        function onFilterChanged() { root.refreshTick++ } }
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
                    DropArea { anchors.fill: parent; keys: ["text/uri-list"]
                        enabled: root.folderDropHover === 0
                        onEntered: drag => {
                            const a = root.dropHandler
                                ? root.dropHandler("probe", drag,
                                                   column.colPath, root.model)
                                : ""
                            if (a.length > 0)
                                drag.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                            else drag.accepted = false }
                        onDropped: drop => {
                            const a = root.dropHandler
                                ? root.dropHandler("drop", drop,
                                                   column.colPath, root.model)
                                : ""
                            if (a.length > 0)
                                drop.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                            else drop.accepted = false } }
                    ListView { id: list; objectName: "columnList"
                        anchors.fill: parent
                        anchors.margins: 8; clip: true
                        model: root.entries(column.colPath, root.refreshTick)
                        delegate: Rectangle { id: entryRow
                            LayoutMirroring.enabled:
                                Qt.application.layoutDirection
                                    === Qt.RightToLeft
                            required property var modelData
                            required property int index
                            width: list.width; height: Theme.sidebarRow
                            radius: Theme.radiusRow
                            color: (root.selections[column.colIndex]
                                       === entryRow.modelData.path
                                    || (column.colIndex === root.activeColumn
                                        && root.multiPaths.indexOf(
                                               entryRow.modelData.path) >= 0))
                                   ? (root.paneActive
                                      ? (area.pressed || area.containsMouse
                                         ? Qt.rgba(Theme.accent.r,
                                                   Theme.accent.g,
                                                   Theme.accent.b, 0.38)
                                         : Theme.selection)
                                      : Theme.sidebarSelection)
                                   : area.pressed
                                     ? Theme.sidebarSelection
                                     : (area.containsMouse ? Theme.hover
                                                           : "transparent")
                            Accessible.role: Accessible.ListItem
                            Accessible.name: entryRow.modelData.displayName || entryRow.modelData.name
                            Accessible.description:
                                (entryRow.modelData.tags || []).length > 0
                                ? qsTr("tagged %1").arg(
                                      entryRow.modelData.tags.join(", "))
                                : ""
                            Accessible.selected:
                                root.selections[column.colIndex]
                                === entryRow.modelData.path
                            Accessible.onPressAction: root.select(
                                column.colIndex, entryRow.modelData,
                                0, entryRow.index)
                            border.width: folderDrop.containsDrag ? 2 : 0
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
                            Text { anchors.left: parent.left; anchors.leftMargin: 31
                                   anchors.right: dots.left
                                   anchors.rightMargin: dots.width > 0 ? 6 : 0
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: entryRow.modelData.displayName || entryRow.modelData.name
                                   textFormat: Text.PlainText
                                   color: Theme.text; elide: Text.ElideRight
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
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
                                   width: visible ? 12 : 0; height: 12
                                   color: Theme.muted }
                            MouseArea { id: area; anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton
                                                 | Qt.RightButton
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
                                    root.dragForceCopy =
                                        (mouse.modifiers & Qt.AltModifier) !== 0
                                    root.select(column.colIndex,
                                                entryRow.modelData,
                                                mouse.modifiers,
                                                entryRow.index) }
                                onClicked: mouse => {
                                    if (mouse.button === Qt.RightButton) {
                                        const p = area.mapToItem(
                                            null, mouse.x, mouse.y)
                                        root.contextRequested(
                                            entryRow.index, p.x, p.y)
                                    } }
                                onDoubleClicked: mouse => {
                                    if (mouse.button === Qt.LeftButton)
                                        root.model.openPath(
                                            entryRow.modelData.path) } }
                            DragHandler { id: dragHandler; target: null
                                acceptedButtons: Qt.LeftButton
                                dragThreshold: 10
                                grabPermissions:
                                    PointerHandler.CanTakeOverFromItems
                                    | PointerHandler.CanTakeOverFromHandlersOfDifferentType
                                onActiveChanged: {
                                    root.dragging = active
                                    if (active) root.paneActivated() } }
                            Drag.active: dragHandler.active
                            Drag.dragType: Drag.Automatic
                            Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
                            Drag.proposedAction: root.dragForceCopy
                                ? Qt.CopyAction : Qt.MoveAction
                            Drag.keys: ["text/uri-list",
                                        "application/x-vision-files"]
                            Drag.mimeData: root.dragMimeFor(
                                               entryRow.modelData.path)
                            Drag.hotSpot.x: width / 2
                            Drag.hotSpot.y: height / 2
                            DropArea { id: folderDrop; anchors.fill: parent
                                enabled: entryRow.modelData.isDir
                                keys: ["text/uri-list"]
                                // Hover released on exit/drop/
                                // destruction (see FileList).
                                property bool hoverCounted: false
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
                                    endHover()
                                    if (root.springLoader)
                                        root.springLoader.disarm(
                                            entryRow.modelData.path,
                                            root.model) }
                                onEntered: drag => {
                                    if (!hoverCounted) {
                                        hoverCounted = true
                                        root.folderDropHover++ }
                                    const a = root.dropHandler
                                        ? root.dropHandler("probe", drag,
                                              entryRow.modelData.path,
                                              root.model) : ""
                                    if (a.length > 0) {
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
                                    } else drag.accepted = false }
                                onDropped: drop => {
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
                    Text { anchors.centerIn: parent; visible: list.count === 0
                           text: qsTr("Empty"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.subhead } } }
            // Preview column
            Rectangle { visible: root.previewPath.length > 0
                        width: visible ? 260 : 0; height: row.height
                        color: "transparent"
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
                                visible: root.preview !== null && root.preview.isImage
                                source: visible ? root.model.fileUrl(root.previewPath) : ""
                                asynchronous: true; cache: true
                                fillMode: Image.PreserveAspectFit
                                sourceSize.width: 464; sourceSize.height: 300 } }
                        FileIcon { anchors.centerIn: parent
                               visible: root.preview === null
                                        || !root.preview.isImage
                                        || previewImg.status === Image.Error
                               width: 96; height: 96
                               name: root.preview !== null ? root.preview.name : ""
                               suffix: root.preview !== null ? (root.preview.suffix || "") : ""
                               kind: root.preview !== null ? (root.preview.kind || "") : ""
                               isDir: false
                               iconSource: root.preview !== null
                                   ? (root.preview.iconUrl || "") : "" } }
                    Text { width: parent.width
                           text: root.preview !== null ? root.preview.name : ""
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                           wrapMode: Text.Wrap; maximumLineCount: 3
                           elide: Text.ElideMiddle }
                    Text { width: parent.width
                           text: root.preview !== null
                                 ? root.preview.size + " · " + root.preview.modified
                                 : ""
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
                                function remove() {
                                    root.model.setTagsForPath(
                                        root.previewPath,
                                        root.previewTags.filter(
                                            function(t) {
                                                return t !== chip.modelData })) }
                                Keys.onSpacePressed: remove()
                                Keys.onReturnPressed: remove()
                                Keys.onEnterPressed: remove()
                                Keys.onDeletePressed: remove()
                                onActiveFocusChanged:
                                    if (chip.activeFocus) {
                                        var pos = chip.mapToItem(
                                            previewFlick.contentItem,
                                            0, 0)
                                        if (pos.y < previewFlick.contentY)
                                            previewFlick.contentY =
                                                Math.max(0, pos.y - 8)
                                        else if (pos.y + chip.height
                                                 > previewFlick.contentY
                                                   + previewFlick.height)
                                            previewFlick.contentY =
                                                pos.y + chip.height
                                                - previewFlick.height + 8
                                    }
                                color: chipArea.pressed ? Theme.selection
                                     : chipArea.containsMouse
                                       ? Theme.capsuleHover : Theme.capsule
                                Behavior on color { ColorAnimation {
                                    duration: Theme.hoverMs } }
                                border.color: chip.activeFocus
                                              ? Theme.focusRing : Theme.hairline
                                border.width: chip.activeFocus ? 1 : 1
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Remove tag %1")
                                                      .arg(chip.modelData)
                                Accessible.onPressAction: remove()
                                Text { id: chipText; anchors.left: parent.left
                                       anchors.right: parent.right
                                       anchors.rightMargin: 22
                                       elide: Text.ElideRight
                                       anchors.leftMargin: 10
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: chip.modelData
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.subhead }
                                GlassIcon { anchors.right: parent.right
                                       anchors.rightMargin: 7
                                       anchors.verticalCenter: parent.verticalCenter
                                       name: "x"; width: 10; height: 10
                                       color: chipArea.containsMouse
                                              ? Theme.text : Theme.muted }
                                MouseArea { id: chipArea
                                    anchors.fill: parent; hoverEnabled: true
                                    onClicked: chip.remove() } } } }
                    Row { visible: !root.model.isArchiveEntryPath(root.previewPath)
                          spacing: 8
                        GlassTextField { id: newTag; width: 150
                                         placeholder: qsTr("Add a tag")
                                         onAccepted: addTagButton.clicked() }
                        GlassButton { id: addTagButton; label: qsTr("Add")
                            enabled: newTag.text.trim().length > 0
                            onClicked: {
                                if (newTag.text.trim().length === 0) return
                                root.model.setTagsForPath(root.previewPath,
                                    root.previewTags.concat([newTag.text.trim()]))
                                newTag.text = ""
                            } } }
                    GlassButton { label: qsTr("Open"); primary: true
                                  onClicked: root.model.openPath(root.previewPath) } } } } } }
}
