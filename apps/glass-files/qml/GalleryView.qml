pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Gallery view: real thumbnails for images (async, capped decode),
// honest glyph tiles for everything else. Same model/selection as list.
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
    signal paneActivated()
    // A folder DropArea sits inside the pane/column DropAreas;
    // while it is hovered the outer areas must stand down or the
    // drop fires twice (folder + pane folder) and the pane label
    // names the wrong destination.
    property int folderDropHover: 0
    property bool dragging: false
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
    GridView {
        id: grid
        anchors.fill: parent; anchors.margins: 20; clip: true
        cellWidth: 152; cellHeight: 138
        model: root.model; interactive: !root.dragging
        // Finder Group by headers ("" label = ungrouped, no header).
        section.property: "groupLabel"
        section.criteria: ViewSection.FullString
        section.delegate: Item {
            required property string section
            width: grid.width
            height: section.length > 0 ? 30 : 0
            visible: section.length > 0
            Text { anchors.left: parent.left; anchors.leftMargin: 4
                anchors.bottom: parent.bottom; anchors.bottomMargin: 6
                text: parent.section; color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold }
        }
        delegate: Rectangle {
            id: cell
            required property int index
            required property string name
            required property string path
            required property bool isDir
            required property bool isImage
            required property var tags
            required property string suffix
            required property string kind
            width: 144; height: 130; radius: 12
            color: root.selectedRows.indexOf(cell.index) >= 0
                   ? (root.paneActive ? Theme.selection
                                      : Theme.sidebarSelection)
                   : (area.containsMouse ? Theme.hover : "transparent")
            border.width: folderDrop.containsDrag ? 2 : 0
            border.color: Theme.accent
            opacity: dragHandler.active ? 0.55 : 1
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs
                easing.type: Easing.OutCubic } }
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            scale: area.pressed ? 0.97 : 1
            Behavior on scale { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            Column { anchors.fill: parent; anchors.margins: 8; spacing: 6
                Item { width: parent.width; height: 84
                    Image { anchors.fill: parent
                            visible: cell.isImage
                            source: cell.isImage ? root.model.fileUrl(cell.path) : ""
                            asynchronous: true; cache: true
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 288; sourceSize.height: 168 }
                    FileIcon { anchors.centerIn: parent; visible: !cell.isImage
                           width: 64; height: 64; name: cell.name
                           suffix: cell.suffix; kind: cell.kind; isDir: cell.isDir } }
                Text { width: parent.width; text: cell.name; color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.subhead
                       horizontalAlignment: Text.AlignHCenter
                       elide: Text.ElideMiddle; maximumLineCount: 2
                       wrapMode: Text.Wrap }
                TagDots { anchors.horizontalCenter: parent.horizontalCenter
                          tags: cell.tags } }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton)
                                root.pressRow(cell.index, mouse.modifiers)
                            else root.paneActivated() }
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) {
                                if (root.selectedRows.indexOf(cell.index) < 0)
                                    root.clickRow(cell.index, 0)
                                const pt = cell.mapToItem(null, mouse.x, mouse.y)
                                root.contextRequested(cell.index, pt.x, pt.y)
                            } else root.releaseRow(cell.index) }
                        onDoubleClicked: root.model.openIndex(cell.index) }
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
            Drag.mimeData: root.dragMime(cell.index)
            Drag.hotSpot.x: width / 2; Drag.hotSpot.y: height / 2
            DropArea { id: folderDrop; anchors.fill: parent
                enabled: cell.isDir; keys: ["text/uri-list"]
                onExited: root.folderDropHover = Math.max(0, root.folderDropHover - 1)
                onEntered: drag => {
                    root.folderDropHover++
                    const a = root.dropHandler
                        ? root.dropHandler("probe", drag, cell.path, root.model)
                        : ""
                    if (a.length > 0)
                        drag.accept(a === "move" ? Qt.MoveAction
                                                  : Qt.CopyAction)
                    else drag.accepted = false }
                onDropped: drop => {
                    const a = root.dropHandler
                        ? root.dropHandler("drop", drop, cell.path, root.model)
                        : ""
                    if (a.length > 0)
                        drop.accept(a === "move" ? Qt.MoveAction
                                                  : Qt.CopyAction)
                    else drop.accepted = false } }
        }
    }
    Column { anchors.centerIn: parent; spacing: 14
        visible: root.model.count === 0
        EmptyState { icon: "gallery"; title: qsTr("Nothing here")
            detail: qsTr("This folder is empty, or the search matches nothing.") }
        GlassButton { anchors.horizontalCenter: parent.horizontalCenter
            label: qsTr("New Folder"); primary: true
            onClicked: root.newFolderRequested() } }
}
