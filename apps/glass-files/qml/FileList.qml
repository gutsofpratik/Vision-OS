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
    property bool suppressClick: false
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
        if (modifiers & Qt.ShiftModifier) clickRow(row, modifiers)
        else if (selectedRows.indexOf(row) < 0) clickRow(row, modifiers)
    }
    function releaseRow(row) {
        if (suppressClick) { suppressClick = false; pendingToggle = -1; return }
        if (pendingToggle === row) {
            pendingToggle = -1; clickRow(row, Qt.ControlModifier)
        }
    }
    function clickRow(row, modifiers) {
        let rows = selectedRows.slice()
        if ((modifiers & Qt.ShiftModifier) && rows.length > 0) {
            const from = rows[rows.length - 1]; rows = []
            for (let i = Math.min(from, row); i <= Math.max(from, row); ++i) rows.push(i)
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
                { label: qsTr("Name"), key: "name", x: 38, w: 0 },
                { label: qsTr("Size"), key: "size", x: -304, w: 76 },
                { label: qsTr("Kind"), key: "kind", x: -220, w: 92 },
                { label: qsTr("Date Added"), key: "added", x: -124, w: 118 } ]
            delegate: Item {
                id: colHead; required property var modelData
                visible: colHead.modelData.key !== "added" || root.showAdded
                         ? (colHead.modelData.key !== "kind" || root.showKind)
                         : false
                x: colHead.modelData.x < 0
                   ? header.width + colHead.modelData.x
                      + (!root.showAdded && colHead.modelData.key !== "added" ? 108 : 0)
                      + (!root.showKind && colHead.modelData.key === "size" ? 92 : 0)
                   : colHead.modelData.x
                // Name column flexes over the columns actually
                // shown (hidden Date/Kind used to shrink its
                // hover/focus box to a stub).
                width: colHead.modelData.w > 0 ? colHead.modelData.w
                     : Math.max(80, header.width - 38
                         - (root.showAdded ? 108 : 0)
                         - 84 - (root.showKind ? 100 : 8))
                height: header.height
                activeFocusOnTab: true
                function sort() {
                    if (root.model.sortKey === modelData.key)
                        root.model.sortAscending = !root.model.sortAscending
                    else { root.model.sortKey = modelData.key
                           root.model.sortAscending = true } }
                Keys.onSpacePressed: sort()
                Keys.onReturnPressed: sort()
                Keys.onEnterPressed: sort()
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
                    Text { id: headText
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, colHead.width - 16)
                        elide: Text.ElideRight
                        text: colHead.modelData.label
                        color: root.model.sortKey === colHead.modelData.key
                               || headArea.containsMouse ? Theme.text
                                                         : Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.callout
                        font.weight: root.model.sortKey === colHead.modelData.key
                                     ? Font.DemiBold : Font.Normal } }
                GlassIcon { anchors.verticalCenter: parent.verticalCenter
                        anchors.right: parent.right; anchors.rightMargin: 2
                        visible: false // single indicator below
                        name: "chevron-down"; width: 10; height: 10
                        color: Theme.muted
                        rotation: root.model.sortAscending ? 180 : 0
                        Behavior on rotation { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                            easing.type: Easing.OutCubic } } }
                MouseArea { id: headArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: colHead.sort() }
            }
        }
        GlassIcon { anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right; anchors.rightMargin: 4
            name: "chevron-down"; width: 10; height: 10
            color: Theme.muted
            rotation: root.model.sortAscending ? 180 : 0
            Behavior on rotation { NumberAnimation {
                duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                easing.type: Easing.OutCubic } } }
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
                color: Theme.dark ? Qt.rgba(1, 1, 1, 0.045)
                                  : Qt.rgba(0, 0, 0, 0.028) } } }
    ListView {
        id: list; anchors.top: header.bottom; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 6; anchors.rightMargin: 6
        anchors.topMargin: 2; clip: true; model: root.model
        interactive: !root.dragging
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
            Text { visible: row.headerH > 0
                anchors.left: parent.left; anchors.leftMargin: 8
                anchors.right: parent.right; anchors.rightMargin: 8
                anchors.bottom: rowBg.top; anchors.bottomMargin: 4
                elide: Text.ElideRight
                text: row.groupLabel; color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold }
            Rectangle {
            id: rowBg
            LayoutMirroring.enabled:
                Qt.application.layoutDirection === Qt.RightToLeft
            y: row.headerH; width: parent.width; height: 24
            radius: 6
            color: root.selectedRows.indexOf(row.index) >= 0
                   ? (root.paneActive
                      ? (area.pressed || area.containsMouse
                         ? Theme.sidebarSelectionHover
                         : Theme.sidebarSelection)
                      : Theme.sidebarSelection)
                   : area.pressed ? Theme.sidebarSelection
                   : area.containsMouse ? Theme.hover
                   // odd-row zebra comes from the band layer
                   // behind the list (painting it here too
                   // doubled the alpha: #f1 vs video #f4)
                   : "transparent"
            Accessible.role: Accessible.ListItem
            Accessible.name: row.displayName
            Accessible.description: row.kind
                + (row.tags.length > 0
                   ? qsTr(", tagged %1").arg(row.tags.join(", ")) : "")
            Accessible.selected:
                root.selectedRows.indexOf(row.index) >= 0
            Accessible.onPressAction: root.clickRow(row.index, 0)
            border.width: folderDrop.containsDrag ? 2 : 0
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
            Text { anchors.left: parent.left; anchors.leftMargin: 32
                anchors.right: dots.left
                anchors.rightMargin: dots.width > 0 ? 8 : 0
                anchors.verticalCenter: parent.verticalCenter
                text: row.displayName; color: Theme.text; elide: Text.ElideRight
                font.family: Theme.font; font.pixelSize: Theme.fontSize }
            TagDots { id: dots; anchors.right: sizeText.left
                anchors.rightMargin: dots.width > 0 ? 10 : 0
                anchors.verticalCenter: parent.verticalCenter
                selected: row.isSelected && root.paneActive
                tags: row.tags }
            Text { id: sizeText; width: 68; anchors.right: kindText.left
                anchors.rightMargin: root.showKind ? 16 : 8
                anchors.verticalCenter: parent.verticalCenter
                text: row.size; horizontalAlignment: Text.AlignRight
                color: row.isSelected && root.paneActive ? Theme.text
                                                         : Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.callout }
            Text { id: kindText; visible: root.showKind
                width: visible ? 84 : 0; anchors.right: addedText.left
                anchors.rightMargin: root.showAdded ? 16 : 8
                anchors.verticalCenter: parent.verticalCenter
                text: row.kind; elide: Text.ElideRight
                color: row.isSelected && root.paneActive ? Theme.text
                                                         : Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.callout }
            Text { id: addedText; visible: root.showAdded
                width: visible ? 118 : 0; anchors.right: parent.right
                anchors.rightMargin: visible ? 8 : 0
                anchors.verticalCenter: parent.verticalCenter
                text: row.added; elide: Text.ElideRight
                color: row.isSelected && root.paneActive ? Theme.text
                                                         : Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.callout }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPressed: mouse => {
                    if (mouse.button === Qt.LeftButton)
                        root.pressRow(row.index, mouse.modifiers)
                    else root.paneActivated() }
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton) {
                        if (root.selectedRows.indexOf(row.index) < 0) root.clickRow(row.index, 0)
                        const p = area.mapToItem(null, mouse.x, mouse.y)
                        root.contextRequested(row.index, p.x, p.y)
                    } else root.releaseRow(row.index) }
                onDoubleClicked: root.model.openIndex(row.index) }
            DragHandler { id: dragHandler; target: null
                acceptedButtons: Qt.LeftButton; dragThreshold: 10
                grabPermissions: PointerHandler.CanTakeOverFromItems
                    | PointerHandler.CanTakeOverFromHandlersOfDifferentType
                onActiveChanged: {
                    root.dragging = active
                    if (active) { root.paneActivated()
                                   root.suppressClick = true } } }
            Drag.active: dragHandler.active
            Drag.dragType: Drag.Automatic
            Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
            Drag.proposedAction: root.dragForceCopy ? Qt.CopyAction
                                                     : Qt.MoveAction
            Drag.keys: ["text/uri-list", "application/x-vision-files"]
            Drag.mimeData: root.dragMime(row.index)
            Drag.hotSpot.x: width / 2; Drag.hotSpot.y: height / 2
            DropArea { id: folderDrop; anchors.fill: parent
                enabled: row.isDir; keys: ["text/uri-list"]
                // Hover counted once per entry and released on exit,
                // drop, or delegate destruction: springing navigates
                // the pane and destroys this delegate mid-drag, and
                // onExited may never fire -- a stuck count would keep
                // the pane background DropArea disabled for good.
                property bool hoverCounted: false
                function endHover() {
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
                    if (!hoverCounted) {
                        hoverCounted = true; root.folderDropHover++ }
                    const a = root.dropHandler
                        ? root.dropHandler("probe", drag, row.path, root.model)
                        : ""
                    if (a.length > 0) {
                        drag.accept(a === "move" ? Qt.MoveAction
                                                  : Qt.CopyAction)
                        // Accepted folder: spring-load after the delay.
                        if (root.springLoader)
                            root.springLoader.arm(row.path, root.model, null, folderDrop)
                    } else drag.accepted = false }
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
    MouseArea { anchors.fill: list; z: -1; acceptedButtons: Qt.RightButton
        // batch702 F1: activate on press, before the menu
        // is built from the active pane.
        onPressed: root.paneActivated()
        onClicked: mouse => { const p = list.mapToItem(null, mouse.x, mouse.y)
                              root.backgroundContext(p.x, p.y) } }
    Text { anchors.centerIn: parent
        visible: root.model.count === 0 && root.model.filter.length > 0
        text: qsTr("No matches for \u201c%1\u201d").arg(root.model.filter)
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.fontSize }
}
