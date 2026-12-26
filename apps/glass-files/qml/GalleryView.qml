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
        if (groupedGrid.grouped) groupedGrid.ensureVisible(row)
        else grid.positionViewAtIndex(row, GridView.Contain) }
    readonly property bool groupedActive: groupedGrid.grouped
    // Visual vertical step in grouped mode (batch704 F4):
    // same column across section boundaries, not +stride.
    function groupedVerticalTarget(row, dir) {
        return groupedGrid.verticalTarget(row, dir) }
    readonly property bool scrolledTop: groupedGrid.grouped
        ? groupedGrid.scrolledTop : grid.contentY > 2
    function stride() {
        return Math.max(1, Math.floor(grid.width / grid.cellWidth)) }
    GridView { id: grid
        anchors.fill: parent; anchors.margins: 20
        anchors.topMargin: groupedGrid.cappedOut ? 48 : 20
        clip: true
        visible: !groupedGrid.grouped
        cellWidth: 152; cellHeight: 150
        model: root.model; interactive: !root.dragging
        delegate: FileGridCell {
            required property int index
            view: root; row: index
            width: 144; height: 148
            thumbHeight: 82; iconSize: 76
            contentMargin: 8; contentSpacing: 6
            imageFillMode: Image.PreserveAspectCrop
            sourceWidth: 288; sourceHeight: 168 }
    }
    // Group by on: sectioned layout with Finder group headers
    // (GridView has no section delegates). Same cells, same
    // selection/drag/drop grammar through this view.
    GroupedGrid { id: groupedGrid; anchors.fill: parent
        view: root; fallbackGrid: grid
        // Gallery thumbnails decode at 288x168: lower cap
        // than Icons (batch704 F7), notice covers the rest.
        groupedCellCap: 320
        itemWidth: 144; itemHeight: 148
        thumbHeight: 82; iconSize: 76
        contentMargin: 8; contentSpacing: 6
        imageFillMode: Image.PreserveAspectCrop
        sourceWidth: 288; sourceHeight: 168 }
    // Background right-click (the signal was wired in FilePane
    // but Gallery never emitted it; Icons always has).
    MouseArea { anchors.fill: parent; z: -1
        acceptedButtons: Qt.RightButton
        // batch702 F1: activate on press, before the menu
        // is built from the active pane.
        onPressed: root.paneActivated()
        onClicked: mouse => { const p = root.mapToItem(null, mouse.x, mouse.y)
                              root.backgroundContext(p.x, p.y) } }
    Text { anchors.centerIn: parent
        visible: root.model.count === 0 && root.model.filter.length > 0
        text: qsTr("No matches for \u201c%1\u201d").arg(root.model.filter)
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.fontSize }
}
