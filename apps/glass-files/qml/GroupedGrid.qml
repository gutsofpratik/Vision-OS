import QtQuick
import QtQuick.Layouts
import GlassUI
// Finder Group by headers for the grid views: GridView has no
// section delegates, so when grouping is on the Icons/Gallery
// views swap their (virtualised) GridView for this sectioned
// layout — a header strip per group, cells flowing under it in
// model order, same FileGridCell and the same selection/drag/
// drop/spring grammar via the owning view. Sections come from
// the model's groupSections() and refresh on every reload,
// regroup, resort, filter change, tag edit and in-place reorder.
// Honest limit: grouped cells are windowed (only near-viewport
// cells instantiate, see the Loader below) but the layout still
// measures every section, so above groupedCellCap the view falls
// back to the virtualised GridView (rows stay in group order,
// headers are dropped) -- instantiating every cell of a
// 3,000-item folder froze Files for 30s+ on open (verified
// Dec 22), which read as the explorer crashing. The fallback is
// announced in-view (cappedOut notice), never silent, and the
// scroll/selection anchor survives the swap both ways.
Item {
    id: root
    required property var view
    // The owning view's virtualised GridView, for anchor
    // hand-off when the cap swaps layouts (batch704 F1).
    property var fallbackGrid: null
    property int itemWidth: 104
    property int itemHeight: 116
    property int cellSpacing: 8
    property int thumbHeight: 56
    property int iconSize: 52
    property int contentMargin: 6
    property int contentSpacing: 4
    // batch962 F8: above the cap headers silently vanished.
    readonly property bool groupingCapped:
        view.model.groupBy !== "none"
        && view.model.count > groupedCellCap
    property int imageFillMode: Image.PreserveAspectFit
    property int sourceWidth: 192
    property int sourceHeight: 112
    readonly property int groupedCellCap: 800
    readonly property bool grouped: view.model.groupBy !== "none"
                                    && view.model.count <= groupedCellCap
    // Scroll-edge + arrow stride read the VISIBLE layout
    // (batch697 testing694 F4/F5): grouped scrolls this
    // Flickable, not the hidden GridView, and its Flow packs
    // floor((W+spacing)/(itemWidth+spacing)) per row.
    readonly property bool scrolledTop: grouped && flick.contentY > 2
    property alias flickItem: flick
    property bool flickInteractive: true
    function perRow() { return Math.max(1, Math.floor(
        (flick.width + cellSpacing) / (itemWidth + cellSpacing))) }
    function cellsInRect(x, y, w, h) {
        let rows = []
        collectCells(flick.contentItem, x, y, w, h, rows)
        return rows }
    function collectCells(item, x, y, w, h, rows) {
        for (let i = 0; i < item.children.length; ++i) {
            const child = item.children[i]
            if (child.view === root.view && child.row !== undefined) {
                const p = child.mapToItem(root.view, 0, 0)
                if (p.x < x + w && p.x + child.width > x
                        && p.y < y + h && p.y + child.height > y)
                    rows.push(child.row)
            } else collectCells(child, x, y, w, h, rows) } }
    property var sections: []
    property int sectionsRevision: 0
    function refreshSections() {
        sectionsRevision++
        sections = grouped ? view.model.groupSections() : []
    }
    onViewChanged: refreshSections()
    onGroupedChanged: refreshSections()
    Component.onCompleted: refreshSections()
    Connections { target: root.view.model as QtObject
        function onGroupChanged() { root.refreshSections() }
        function onPathChanged() { root.refreshSections() }
        function onSortChanged() { root.refreshSections() }
        function onFilterChanged() { root.refreshSections() }
        function onTagsChanged() { root.refreshSections() }
        function onEntriesReordered() { root.refreshSections() } }
    // Arrow-stepping in grouped mode: ensureVisible was a
    // no-op here (only the virtualised GridView scrolled), so
    // the selection walked below the fold.
    function ensureVisible(row) {
        if (!grouped) return
        const cell = findCell(flick.contentItem, row)
        if (!cell) return
        const pos = cell.mapToItem(flick.contentItem, 0, 0)
        if (pos.y < flick.contentY)
            flick.contentY = Math.max(0, pos.y - 8)
        else if (pos.y + cell.height > flick.contentY + flick.height)
            flick.contentY = Math.min(
                Math.max(0, flick.contentHeight - flick.height),
                pos.y + cell.height - flick.height + 8)
    }
    function findCell(item, row) {
        for (let i = 0; i < item.children.length; ++i) {
            const child = item.children[i]
            if (child.view === root.view && child.row === row)
                return child
            const hit = findCell(child, row)
            if (hit) return hit
        }
        return null
    }
    Text { visible: root.groupingCapped; z: 5
        anchors.top: parent.top; anchors.topMargin: 6
        anchors.horizontalCenter: parent.horizontalCenter
        text: qsTr("Grouped by %1 — headers are hidden above %2 items")
              .arg(root.view.model.groupBy).arg(root.groupedCellCap)
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.subhead
        Accessible.role: Accessible.StaticText
        Accessible.name: text }
    Flickable {
        id: flick
        anchors.fill: parent; anchors.margins: 20; clip: true
        visible: root.grouped
        interactive: root.flickInteractive && !root.view.dragging
        contentWidth: width; contentHeight: col.implicitHeight
        // ColumnLayout, not Column: a plain Column positioner
        // inside a Flickable does not reflow Repeater delegates
        // whose width binds to the column (sections overlapped
        // their headers, verified in a qmltest harness).
        ColumnLayout { id: col; width: flick.width; spacing: 18
            Repeater { model: root.sections
                delegate: ColumnLayout {
                    id: sec
                    required property var modelData
                    Layout.fillWidth: true; spacing: 8
                    Text { text: sec.modelData.label
                        textFormat: Text.PlainText
                        Layout.fillWidth: true; elide: Text.ElideRight
                        horizontalAlignment:
                            Qt.application.layoutDirection
                                === Qt.RightToLeft
                            ? Text.AlignRight : Text.AlignLeft
                        leftPadding: 4; rightPadding: 4
                        color: Theme.muted
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        font.weight: Font.DemiBold }
                    Flow { Layout.fillWidth: true
                        layoutDirection: Qt.application.layoutDirection
                        spacing: root.cellSpacing
                        // Explicit height from the row count:
                        // the layout needs it before the Flow
                        // has laid its cells out.
                        readonly property int perRow: Math.max(1,
                            Math.floor((width + root.cellSpacing)
                                       / (root.itemWidth
                                          + root.cellSpacing)))
                        readonly property int rows: Math.ceil(
                            sec.modelData.count / perRow)
                        Layout.preferredHeight:
                            rows * root.itemHeight
                            + (rows - 1) * root.cellSpacing
                        Repeater { model: sec.modelData.count
                            delegate: FileGridCell {
                                required property int index
                                // Revision read: a tag edit or
                                // reorder refreshes sections and
                                // must re-read every row map.
                                property var entry: {
                                    root.sectionsRevision
                                    return root.view.model.entryForRow(
                                        sec.modelData.start + index) }
                                view: root.view
                                row: sec.modelData.start + index
                                name: entry.name || ""
                                displayName: entry.displayName || entry.name || ""
                                path: entry.path || ""
                                isDir: entry.isDir || false
                                isImage: entry.isImage || false
                                suffix: entry.suffix || ""
                                kind: entry.kind || ""
                                tags: entry.tags || []
                                iconUrl: entry.iconUrl || ""
                                width: root.itemWidth
                                height: root.itemHeight
                                thumbHeight: root.thumbHeight
                                iconSize: root.iconSize
                                contentMargin: root.contentMargin
                                contentSpacing: root.contentSpacing
                                imageFillMode: root.imageFillMode
                                sourceWidth: root.sourceWidth
                                sourceHeight: root.sourceHeight } } } } } }
    }
}
