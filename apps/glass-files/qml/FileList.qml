import QtQuick
import GlassUI
import GlassFiles
// Finder list: sortable headers, drawn icons, tag dots, multi-select,
// right-click context, double-click open.
Item {
    id: root
    property var selectedRows: []
    signal selectionChanged(var rows)
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal newFolderRequested()
    signal middleRequested(int row) // batch962

    // Dual pane: this view renders whichever pane model it is given
    // (the Files singleton for pane one, a FilesPane for pane two).
    property var model: Files
    property string paneId: ""
    property bool paneActive: true
    // Main.performDrop(mode, event, destDir, destModel) -> action
    property var dropHandler: null
    // Main's SpringLoader: folder DropAreas arm it on accepted
    // hover, disarm on drag-leave (see SpringLoader.qml).
    property var springLoader: null
    signal paneActivated()
    // A folder DropArea sits inside the pane/column DropAreas;
    // while it is hovered the outer areas must stand down or the
    // drop fires twice (folder + pane folder) and the pane label
    // names the wrong destination.
    property int folderDropHover: 0
    property bool dragging: false
    // Narrow panes (dual / inspector open) drop the widest columns
    // instead of pushing Date/Size/Kind off the left edge.
    readonly property bool showAdded: root.width >= 560
    readonly property bool showKind: root.width >= 430
    readonly property bool scrolledTop: list.contentY > 2
    property bool dragForceCopy: false // Option/Alt held at press
    property int pendingToggle: -1
    property int pendingCollapse: -1
    property bool suppressClick: false
    // batch762 (Testing 759): sort is inert where the model
    // cannot reorder (Recents keeps recency order); marquee +
    // drag-mime cache + edge auto-scroll state below.
    readonly property bool sortEnabled: model.specialMode !== "recents"
    property var dragMimeCache: ({})
    property real marqueeX0: 0; property real marqueeY0: 0
    property real marqueeX1: 0; property real marqueeY1: 0
    property bool marqueeActive: false
    property var marqueeBase: []
    property real dragPointerX: 0; property real dragPointerY: 0
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    function openSelection(row) {
        const rows = selectedRows.indexOf(row) >= 0 ? selectedRows : [row]
        let paths = []
        for (let i = 0; i < rows.length; ++i) {
            const m = model.infoMap(rows[i]); if (m.path) paths.push(m.path) }
        // Paths captured first: opening a folder navigates and
        // would renumber every later row index.
        for (let i = 0; i < paths.length; ++i) model.openPath(paths[i])
    }
    function bgPress(mx, my, modifiers, button) {
        paneActivated()
        if (button !== Qt.LeftButton) return
        marqueeX0 = marqueeX1 = mx; marqueeY0 = marqueeY1 = my
        marqueeActive = true
        marqueeBase = (modifiers & (Qt.ControlModifier | Qt.MetaModifier))
                      ? selectedRows.slice() : []
        if (marqueeBase.length === 0 && selectedRows.length > 0) {
            selectedRows = []; selectionChanged([]) }
    }
    function bgMove(mx, my) {
        if (!marqueeActive) return
        marqueeX1 = mx; marqueeY1 = my
        const top = Math.min(marqueeY0, my) + list.contentY
        const bot = Math.max(marqueeY0, my) + list.contentY
        let rows = marqueeBase.slice()
        for (let i = 0; i < model.count; ++i) {
            const it = list.itemAtIndex(i)
            const y0 = it ? it.y : i * 24, y1 = y0 + (it ? it.height : 24)
            if (y1 > top && y0 < bot && rows.indexOf(i) < 0) rows.push(i) }
        selectedRows = rows; selectionChanged(rows)
    }
    function bgRelease() { marqueeActive = false }
    function dragPaths(row) {
        const rows = selectedRows.indexOf(row) >= 0 ? selectedRows : [row]
        let out = []
        for (let i = 0; i < rows.length; ++i) {
            const m = model.infoMap(rows[i])
            if (m.path) out.push(m.path)
        }
        return out
    }
    function dragMime(row) {
        const paths = dragPaths(row)
        let urls = []
        for (let i = 0; i < paths.length; ++i) urls.push(model.fileUrl(paths[i]))
        // Payload lines are file URLs, not raw paths: percent-encoding
        // keeps a newline in a filename from splitting the payload.
        return { "text/uri-list": urls.join("\r\n"),
                 "text/plain": paths.join("\n"),
                 "application/x-vision-files": paneId + "\n"
                     + (dragForceCopy ? "copy" : "auto") + "\n"
                     + urls.join("\n") }
    }
    // Selection settles on press (Finder grammar) so the drag mime
    // data is final before the drag threshold; pressing a selected
    // item keeps a multi-selection for dragging, Ctrl/Cmd-toggle of
    // a selected item defers to release so it can still be dragged.
    function pressRow(row, modifiers) {
        paneActivated()
        dragForceCopy = (modifiers & Qt.AltModifier) !== 0
        suppressClick = false
        if ((modifiers & (Qt.ControlModifier | Qt.MetaModifier))
                && selectedRows.indexOf(row) >= 0) {
            pendingToggle = row; return
        }
        pendingToggle = -1
        // Plain press on one of many keeps the selection for a
        // possible drag; release without drag collapses to it.
        pendingCollapse = (!(modifiers & (Qt.ShiftModifier
                              | Qt.ControlModifier | Qt.MetaModifier))
                           && selectedRows.length > 1
                           && selectedRows.indexOf(row) >= 0) ? row : -1
        if (modifiers & Qt.ShiftModifier) clickRow(row, modifiers)
        else if (selectedRows.indexOf(row) < 0) clickRow(row, modifiers)
    }
    function releaseRow(row) {
        if (suppressClick) { suppressClick = false; pendingToggle = -1
                              pendingCollapse = -1; return }
        if (pendingToggle === row) {
            pendingToggle = -1; clickRow(row, Qt.ControlModifier)
        } else if (pendingCollapse === row) {
            pendingCollapse = -1; clickRow(row, 0)
        }
    }
    function clickRow(row, modifiers) {
        let rows = selectedRows.slice()
        if ((modifiers & Qt.ShiftModifier) && rows.length > 0) {
            const from = rows[rows.length - 1]
            // Ctrl+Shift adds the range (union), plain Shift replaces.
            if (!(modifiers & (Qt.ControlModifier | Qt.MetaModifier))) rows = []
            for (let i = Math.min(from, row); i <= Math.max(from, row); ++i)
                if (rows.indexOf(i) < 0) rows.push(i)
        } else if (modifiers & (Qt.ControlModifier | Qt.MetaModifier)) {
            const at = rows.indexOf(row)
            if (at >= 0) rows.splice(at, 1); else rows.push(row)
        } else rows = [row]
        selectedRows = rows; selectionChanged(rows)
    }
    function ensureVisible(row) {
        list.positionViewAtIndex(row, ListView.Contain) }
    Item {
        id: header; anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: 26
        Repeater {
            // Video f-0242 columns: Name | Size | Kind | Date
            // Added, right cluster tight (Size 63 / Kind 77 /
            // Date 115 frame px), header hairline separators
            // between columns, sort chevron at the far right.
            model: [
                { label: qsTr("Name"), key: "name", w: 0 },
                { label: qsTr("Size"), key: "size", w: 68 },
                { label: qsTr("Kind"), key: "kind", w: 84 },
                { label: qsTr("Date Added"), key: "added", w: 118 } ]
            delegate: Item {
                id: colHead; required property var modelData
                visible: colHead.modelData.key !== "added" || root.showAdded
                         ? (colHead.modelData.key !== "kind" || root.showKind)
                         : false
                // Header boxes sit exactly over their value
                // columns (list margins 6 + row margins 8/16).
                function colX(key) {
                    const W = header.width
                    if (key === "added") return W - 138
                    if (key === "kind") return root.showAdded ? W - 238 : W - 104
                    if (key === "size") return root.showAdded ? W - 322
                        : root.showKind ? W - 188 : W - 88
                    return 38 }
                x: colX(colHead.modelData.key)
                width: colHead.modelData.w > 0 ? colHead.modelData.w
                     : Math.max(60, colX("size") - 46)
                height: header.height
                activeFocusOnTab: visible && root.sortEnabled
                onVisibleChanged: if (!visible && activeFocus) focus = false
                function sort() {
                    if (!root.sortEnabled) return
                    root.paneActivated()
                    if (root.model.sortKey === modelData.key)
                        root.model.applySort(modelData.key,
                                             !root.model.sortAscending)
                    else root.model.applySort(modelData.key, true) }
                Keys.onSpacePressed: event => { if (!event.isAutoRepeat) sort() }
                Keys.onReturnPressed: event => { if (!event.isAutoRepeat) sort() }
                Keys.onEnterPressed: event => { if (!event.isAutoRepeat) sort() }
                Rectangle { anchors.fill: parent
                    anchors.topMargin: 3; anchors.bottomMargin: 3
                    anchors.leftMargin: -6; anchors.rightMargin: 2
                    radius: Theme.radiusChip
                    color: headArea.pressed ? Theme.selection
                         : headArea.containsMouse ? Theme.hover
                                                  : "transparent"
                    border.color: colHead.activeFocus
                                  ? Theme.focusRing : "transparent"
                    border.width: colHead.activeFocus ? 1 : 0
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } } }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Sort by %1").arg(modelData.label)
                Accessible.description:
                    root.model.sortKey === modelData.key
                    ? qsTr("Sorted %1").arg(root.model.sortAscending
                                            ? qsTr("ascending")
                                            : qsTr("descending")) : ""
                Accessible.onPressAction: sort()
                // Label+chevron as one group: Size right-aligns the
                // group to the values' right edge (the old fixed
                // 64px label box sat 16px left of the figures).
                Rectangle { visible: colHead.modelData.key !== "name"
                    anchors.left: parent.left; anchors.leftMargin: -8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 1; height: 14; color: Theme.separator }
                Row { anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    spacing: 3
                    Text { id: headText; textFormat: Text.PlainText
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, colHead.width - 16)
                        elide: Text.ElideRight
                        text: colHead.modelData.label
                        color: root.model.sortKey === colHead.modelData.key
                               || headArea.containsMouse ? Theme.text
                                                         : Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.callout
                        font.weight: root.model.sortKey === colHead.modelData.key
                                     ? Font.DemiBold : Font.Normal }
                    GlassIcon { anchors.verticalCenter: parent.verticalCenter
                        visible: root.model.sortKey === colHead.modelData.key
                        name: "chevron-down"; width: 10; height: 10
                        color: Theme.muted
                        rotation: root.model.sortAscending ? 180 : 0
                        Behavior on rotation { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                            easing.type: Easing.OutCubic } } } }
                MouseArea { id: headArea; anchors.fill: parent
                            hoverEnabled: true
                            enabled: root.sortEnabled
                            onClicked: { colHead.forceActiveFocus()
                                         colHead.sort() }
                            onWheel: wheel => {
                                const maxY = Math.max(0, list.contentHeight
                                                         - list.height)
                                list.contentY = Math.max(0, Math.min(maxY,
                                    list.contentY
                                    - wheel.angleDelta.y / 120 * 72)) } }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.leftMargin: 8; anchors.right: parent.right
            anchors.rightMargin: 8; height: 1; color: Theme.separator }
    }
    // Zebra continues through empty rows to the bottom edge
    // (video f-0242/f-0384): bands behind the list, phase-locked
    // to row parity while scrolling. Real rows paint over them.
    Item { anchors.top: header.bottom; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 6; anchors.rightMargin: 6
        anchors.topMargin: 2; clip: true
        Repeater { model: Math.ceil(parent.height / 48) + 1
            delegate: Rectangle { required property int index
                width: parent.width; height: 24; radius: 6
                y: index * 48 + 24 - (list.contentY % 48)
                // No zebra under Increase Contrast (bands were
                // fixed-alpha with no IC step); grouped rows are
                // taller than 24 so bands are decoration only.
                // batch962 F10: off under Reduce Transparency too.
                color: Theme.increaseContrast ? "transparent"
                     : Theme.grouped
                opacity: Theme.solidGlass ? 0 : 0.5 } } }
    ListView {
        id: list; anchors.top: header.bottom; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 6; anchors.rightMargin: 6
        anchors.topMargin: 2; clip: true; model: root.model
        interactive: !root.dragging
        Accessible.role: Accessible.List
        Accessible.name: qsTr("%1 items").arg(root.model.count)
        delegate: Item {
            id: row
            required property int index; required property string name
            required property string path
            required property bool isDir; required property string size
            required property string added; required property string suffix
            required property string kind; required property var tags
            required property string groupLabel
            required property bool groupStart
            required property string iconUrl
            required property string displayName
            // Finder Group by header strip on the group's first
            // row (section delegates do not instantiate under
            // ComponentBehavior: Bound on Qt 6.4).
            readonly property int headerH:
                row.groupStart && row.groupLabel.length > 0 ? 26 : 0
            readonly property bool isSelected:
                root.selectedRows.indexOf(row.index) >= 0
            width: list.width; height: 24 + row.headerH
            Text { visible: row.headerH > 0; textFormat: Text.PlainText
                Accessible.role: Accessible.Heading
                Accessible.name: row.groupLabel
                anchors.left: parent.left; anchors.leftMargin: 8
                anchors.right: parent.right; anchors.rightMargin: 8
                anchors.bottom: rowBg.top; anchors.bottomMargin: 4
                elide: Text.ElideRight
                text: row.groupLabel; color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold }
            MouseArea { id: groupHeaderArea; visible: row.headerH > 0
                anchors.top: parent.top; anchors.left: parent.left
                anchors.right: parent.right; height: row.headerH
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                preventStealing: true
                onPressed: mouse => {
                    const p = groupHeaderArea.mapToItem(list, mouse.x, mouse.y)
                    if (mouse.button === Qt.RightButton) {
                        root.paneActivated()
                        const g = groupHeaderArea.mapToItem(null, mouse.x, mouse.y)
                        root.backgroundContext(g.x, g.y)
                    } else root.bgPress(p.x, p.y, mouse.modifiers, mouse.button) }
                onPositionChanged: mouse => {
                    const p = groupHeaderArea.mapToItem(list, mouse.x, mouse.y)
                    root.bgMove(p.x, p.y) }
                onReleased: root.bgRelease() }
            Rectangle {
            id: rowBg
            LayoutMirroring.enabled:
                Qt.application.layoutDirection === Qt.RightToLeft
            y: row.headerH; width: parent.width; height: 24
            radius: 6
            color: root.selectedRows.indexOf(row.index) >= 0
                   ? (root.paneActive ? Theme.selection
                                      : Theme.sidebarSelection)
                   : area.pressed ? Theme.sidebarSelection
                   : area.containsMouse ? Theme.hover
                   // odd-row zebra comes from the band layer
                   // behind the list (painting it here too
                   // doubled the alpha: #f1 vs video #f4)
                   : "transparent"
            // batch962 F5 roving focus: selected row (or first)
            // is the Tab stop, ring + Space/Return select.
            activeFocusOnTab: root.selectedRows.length > 0
                ? root.selectedRows[0] === row.index
                : row.index === 0
            Keys.onSpacePressed: root.clickRow(row.index, 0)
            Keys.onReturnPressed: root.model.openIndex(row.index)
            Keys.onEnterPressed: root.model.openIndex(row.index)
            Accessible.role: Accessible.ListItem
            Accessible.focusable: true
            Accessible.name: row.displayName
            Accessible.description: row.kind
                + (row.size.length > 0 ? ", " + row.size : "")
                + (row.added.length > 0 ? ", " + row.added : "")
                + (row.tags.length > 0
                   ? qsTr(", tagged %1").arg(row.tags.join(", ")) : "")
                + (root.selectedRows.length > 1
                   ? qsTr(", %1 selected").arg(root.selectedRows.length)
                   : "")
            Accessible.selected:
                root.selectedRows.indexOf(row.index) >= 0
            Accessible.onPressAction: root.openSelection(row.index)
            Accessible.onShowMenuAction: {
                if (root.selectedRows.indexOf(row.index) < 0)
                    root.clickRow(row.index, 0)
                const p = rowBg.mapToItem(null, 40, 12)
                root.contextRequested(row.index, p.x, p.y) }
            border.width: folderDrop.containsDrag && folderDrop.dropAccepted ? 2
                        : rowBg.activeFocus ? 1 : 0
            border.color: Theme.focusRing
            opacity: dragHandler.active ? 0.55 : 1
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs
                easing.type: Easing.OutCubic } }
            Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
            FileIcon { anchors.left: parent.left; anchors.leftMargin: 6
                anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18
                name: row.name; suffix: row.suffix; kind: row.kind
                isDir: row.isDir; iconSource: row.iconUrl }
            Text { id: nameText; anchors.left: parent.left; anchors.leftMargin: 32
                anchors.right: dots.left; anchors.rightMargin: dots.width > 0 ? 8 : 0
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText; text: row.displayName; color: Theme.text; elide: Text.ElideRight
                font.family: Theme.font; font.pixelSize: Theme.fontSize }
            GlassTooltip { text: row.displayName
                shown: area.containsMouse && nameText.truncated }
            TagDots { id: dots; anchors.right: sizeText.left
                anchors.rightMargin: dots.width > 0 ? 10 : 0
                anchors.verticalCenter: parent.verticalCenter
                selected: row.isSelected && root.paneActive
                tags: row.tags }
            Text { id: sizeText; width: 68; anchors.right: kindText.left
                anchors.rightMargin: root.showKind ? 16 : 8
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText; text: row.size; horizontalAlignment: Text.AlignRight
                color: row.isSelected && root.paneActive ? Theme.text
                                                         : Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.callout }
            Text { id: kindText; visible: root.showKind
                width: visible ? 84 : 0; anchors.right: addedText.left
                anchors.rightMargin: root.showAdded ? 16 : 8
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText; text: row.kind; elide: Text.ElideRight
                color: row.isSelected && root.paneActive ? Theme.text
                                                         : Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.callout }
            Text { id: addedText; visible: root.showAdded
                width: visible ? 118 : 0; anchors.right: parent.right
                anchors.rightMargin: visible ? 8 : 0
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText; text: row.added; elide: Text.ElideRight
                color: row.isSelected && root.paneActive ? Theme.text
                                                         : Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.callout }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                 | Qt.MiddleButton
                onPressed: mouse => {
                    if (mouse.button === Qt.LeftButton)
                        root.pressRow(row.index, mouse.modifiers)
                    else root.paneActivated() }
                onClicked: mouse => {
                    if (mouse.button === Qt.MiddleButton)
                        root.middleRequested(row.index)
                    else if (mouse.button === Qt.RightButton) {
                        if (root.selectedRows.indexOf(row.index) < 0) root.clickRow(row.index, 0)
                        const p = area.mapToItem(null, mouse.x, mouse.y)
                        root.contextRequested(row.index, p.x, p.y)
                    } else root.releaseRow(row.index) }
                onDoubleClicked: mouse => {
                    if (mouse.button !== Qt.LeftButton) return
                    if (mouse.modifiers & (Qt.ControlModifier
                            | Qt.MetaModifier | Qt.ShiftModifier)) return
                    root.pendingCollapse = -1
                    root.openSelection(row.index) } }
            DragHandler { id: dragHandler; target: null
                acceptedButtons: Qt.LeftButton; dragThreshold: 10
                grabPermissions: PointerHandler.CanTakeOverFromItems
                    | PointerHandler.CanTakeOverFromHandlersOfDifferentType
                onActiveChanged: {
                    root.dragging = active
                    if (active) { root.paneActivated()
                                   root.suppressClick = true
                                   root.pendingCollapse = -1
                                   root.dragMimeCache =
                                       root.dragMime(row.index) } }
                onCentroidChanged: {
                    root.dragPointerX = centroid.scenePosition.x
                    root.dragPointerY = centroid.scenePosition.y }
                Component.onDestruction: if (active) root.dragging = false }
            Drag.active: dragHandler.active
            Drag.dragType: Drag.Automatic
            Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
            Drag.proposedAction: root.dragForceCopy ? Qt.CopyAction
                                                     : Qt.MoveAction
            Drag.keys: ["text/uri-list", "application/x-vision-files"]
            Drag.mimeData: root.dragMimeCache
            Drag.hotSpot.x: width / 2; Drag.hotSpot.y: height / 2
            DropArea { id: folderDrop; anchors.fill: parent
                enabled: row.isDir; keys: ["text/uri-list"]
                // Hover counted once per entry and released on exit,
                // drop, or delegate destruction: springing navigates
                // the pane and destroys this delegate mid-drag, and
                // onExited may never fire -- a stuck count would keep
                // the pane background DropArea disabled for good.
                property bool hoverCounted: false
                property bool dropAccepted: false
                function endHover() {
                    dropAccepted = false
                    if (hoverCounted) {
                        hoverCounted = false
                        root.folderDropHover =
                            Math.max(0, root.folderDropHover - 1) } }
                Component.onDestruction: {
                    endHover()
                    if (root.springLoader)
                        root.springLoader.disarm(row.path, root.model) }
                onExited: {
                    endHover()
                    if (root.springLoader)
                        root.springLoader.disarm(row.path, root.model) }
                onEntered: drag => {
                    const a = root.dropHandler
                        ? root.dropHandler("probe", drag, row.path, root.model)
                        : ""
                    if (a.length > 0) {
                        // Count/paint only after the probe accepts,
                        // else a rejected folder blocks pane fallback.
                        dropAccepted = true
                        if (!hoverCounted) {
                            hoverCounted = true; root.folderDropHover++ }
                        drag.accept(a === "move" ? Qt.MoveAction
                                                  : Qt.CopyAction)
                        if (root.springLoader)
                            root.springLoader.arm(row.path, root.model, null, folderDrop)
                    } else { drag.accepted = false; endHover() } }
                onDropped: drop => {
                    endHover()
                    if (root.springLoader) root.springLoader.commit()
                    const a = root.dropHandler
                        ? root.dropHandler("drop", drop, row.path, root.model)
                        : ""
                    if (a.length > 0)
                        drop.accept(a === "move" ? Qt.MoveAction
                                                  : Qt.CopyAction)
                    else drop.accepted = false } }
            SpringProgress {
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: 8; anchors.rightMargin: 8
                anchors.bottom: parent.bottom; anchors.bottomMargin: 3
                loader: root.springLoader
                surface: folderDrop
                paneActive: root.paneActive
                label: row.displayName }
            }
        }
    }
    GlassScrollBar { target: list; mode: "always"
        anchors.right: parent.right; anchors.rightMargin: 1
        anchors.top: header.bottom; anchors.bottom: parent.bottom }
    MouseArea { anchors.fill: list; z: -1
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        onPressed: mouse => {
            if (mouse.button === Qt.RightButton) {
                root.paneActivated()
                const p = list.mapToItem(null, mouse.x, mouse.y)
                root.backgroundContext(p.x, p.y)
            } else root.bgPress(mouse.x, mouse.y, mouse.modifiers,
                                mouse.button) }
        onPositionChanged: mouse => root.bgMove(mouse.x, mouse.y)
        onReleased: root.bgRelease() }
    Rectangle { visible: root.marqueeActive; z: 5
        x: list.x + Math.min(root.marqueeX0, root.marqueeX1)
        y: list.y + Math.min(root.marqueeY0, root.marqueeY1)
        width: Math.abs(root.marqueeX1 - root.marqueeX0)
        height: Math.abs(root.marqueeY1 - root.marqueeY0)
        color: Theme.selection; border.color: Theme.focusRing
        border.width: 1 }
    // Edge auto-scroll while dragging a row past the viewport.
    Timer { id: edgeScroll; interval: 30; repeat: true
        running: root.dragging
        onTriggered: {
            const p = list.mapFromItem(null, root.dragPointerX,
                                       root.dragPointerY)
            const maxY = Math.max(0, list.contentHeight - list.height)
            if (p.y < 28) list.contentY = Math.max(0, list.contentY - 14)
            else if (p.y > list.height - 28)
                list.contentY = Math.min(maxY, list.contentY + 14) } }
    Text { anchors.centerIn: parent; textFormat: Text.PlainText
        width: Math.max(0, parent.width - 32)
        horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        visible: root.model.count === 0 && root.model.filter.length > 0
        text: qsTr("No matches for \u201c%1\u201d").arg(root.model.filter)
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.fontSize }
}
