import QtQuick
import GlassUI
import GlassFiles
// Finder icon view: large drawn icons / image thumbnails, name below,
// multi-select + context, double-click open.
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
    // Plain click on one of a multi-selection collapses to it
    // on release (Finder); a drag cancels via suppressClick
    // (batch697 testing694 F2).
    property int pendingCollapse: -1
    property bool suppressClick: false
    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    Accessible.role: Accessible.List
    Accessible.name: qsTr("Icon view")
    Accessible.description: qsTr("%1 items").arg(model.count)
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
        pendingCollapse = -1
        if ((modifiers & (Qt.ControlModifier | Qt.MetaModifier))
                && selectedRows.indexOf(row) >= 0) {
            pendingToggle = row; return
        }
        pendingToggle = -1
        if (modifiers & Qt.ShiftModifier) clickRow(row, modifiers)
        else if (selectedRows.indexOf(row) < 0) clickRow(row, modifiers)
        else if (selectedRows.length > 1) pendingCollapse = row
    }
    function releaseRow(row) {
        if (suppressClick) { suppressClick = false
                             pendingToggle = -1; pendingCollapse = -1
                             return }
        if (pendingToggle === row) {
            pendingToggle = -1; clickRow(row, Qt.ControlModifier)
        } else if (pendingCollapse === row) {
            pendingCollapse = -1; clickRow(row, 0)
        }
    }
    // Marquee (rubber-band) selection geometry, root coords.
    function marqueeRows(x, y, w, h) {
        if (groupedGrid.grouped)
            return groupedGrid.cellsInRect(x, y, w, h)
        let rows = []
        const per = Math.max(1, Math.floor(grid.width / grid.cellWidth))
        for (let i = 0; i < model.count; ++i) {
            const col = rtl ? per - 1 - (i % per) : i % per
            const cx = grid.x + col * grid.cellWidth
            const cy = grid.y + Math.floor(i / per) * grid.cellHeight
                       - grid.contentY
            if (cx < x + w && cx + grid.cellWidth > x
                    && cy < y + h && cy + grid.cellHeight > y)
                rows.push(i)
        }
        return rows
    }
    function clickRow(row, modifiers) {
        // batch702 F1: activate on press, before the menu
        // is built from the active pane.
        onPressed: root.paneActivated()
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
    readonly property bool scrolledTop:
        grid.contentY > 2 || groupedGrid.scrolledTop
    function stride() {
        return groupedGrid.grouped ? groupedGrid.perRow
            : Math.max(1, Math.floor(grid.width / grid.cellWidth)) }
    GridView {
        id: grid; anchors.fill: parent; anchors.margins: 20
        anchors.topMargin: groupedGrid.cappedOut ? 48 : 20
        clip: true
        visible: !groupedGrid.grouped
        // Cell shrinks at narrow pane widths instead of clipping
        // (F9); background drag is marquee, not flick (F3) --
        // wheel + scrollbar still scroll.
        cellWidth: Math.min(112, Math.max(72, root.width - 40))
        cellHeight: 120; model: root.model
        layoutDirection: root.rtl ? Qt.RightToLeft : Qt.LeftToRight
        interactive: false
        delegate: FileGridCell {
            required property int index
            view: root; row: index
            width: grid.cellWidth - 8; height: 116 }
    }
    // Group by on: sectioned layout with Finder group headers
    // (GridView has no section delegates). Same cells, same
    // selection/drag/drop grammar through this view.
    GroupedGrid { id: groupedGrid; anchors.fill: parent
        view: root; fallbackGrid: grid
        flickInteractive: false
        itemWidth: Math.min(104, Math.max(64, root.width - 48)) }
    // Background: left click clears, left drag marquees,
    // right click is the background menu (F3). Behind cells,
    // so cell presses win; gaps/empty area land here.
    MouseArea { id: bgArea; anchors.fill: parent; z: -1
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property real startX: 0; property real startY: 0
        property bool marquee: false
        property var baseRows: []
        onPressed: mouse => {
            root.paneActivated()
            if (mouse.button !== Qt.LeftButton) return
            startX = mouse.x; startY = mouse.y; marquee = false
            baseRows = (mouse.modifiers & Qt.ShiftModifier)
                       ? root.selectedRows.slice() : [] }
        onPositionChanged: mouse => {
            if (!(mouse.buttons & Qt.LeftButton)) return
            if (Math.abs(mouse.x - startX) > 4
                    || Math.abs(mouse.y - startY) > 4)
                marquee = true
            if (!marquee) return
            marqueeRect.x = Math.min(startX, mouse.x)
            marqueeRect.y = Math.min(startY, mouse.y)
            marqueeRect.width = Math.abs(mouse.x - startX)
            marqueeRect.height = Math.abs(mouse.y - startY)
            let rows = baseRows.slice()
            const hit = root.marqueeRows(marqueeRect.x, marqueeRect.y,
                                         marqueeRect.width,
                                         marqueeRect.height)
            for (let i = 0; i < hit.length; ++i)
                if (rows.indexOf(hit[i]) < 0) rows.push(hit[i])
            root.selectedRows = rows; root.selectionChanged(rows) }
        onReleased: mouse => {
            if (mouse.button !== Qt.LeftButton) return
            if (!marquee && baseRows.length === 0) {
                root.selectedRows = []; root.selectionChanged([]) }
            marquee = false }
        onClicked: mouse => {
            if (mouse.button !== Qt.RightButton) return
            const p = root.mapToItem(null, mouse.x, mouse.y)
            root.backgroundContext(p.x, p.y) } }
    Rectangle { id: marqueeRect; visible: bgArea.marquee; z: 10
        color: Qt.rgba(Theme.accent.r, Theme.accent.g,
                       Theme.accent.b, 0.15)
        border.width: 1; border.color: Theme.accent }
    GlassScrollBar { target: groupedGrid.grouped
                             ? groupedGrid.flickItem : grid
        mode: "automatic"
        anchors.right: parent.right; anchors.top: parent.top
        anchors.bottom: parent.bottom }
    Text { anchors.centerIn: parent
        visible: root.model.count === 0 && root.model.filter.length > 0
        textFormat: Text.PlainText
        width: Math.min(implicitWidth, Math.max(0, root.width - 40))
        elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        text: qsTr("No matches for \u201c%1\u201d").arg(root.model.filter)
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.fontSize }
}
