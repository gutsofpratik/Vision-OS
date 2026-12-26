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
    // Per-view cap (batch704 F7): Gallery cells decode
    // 288x168 thumbnails, so Gallery passes a lower cap.
    property int groupedCellCap: 800
    readonly property bool grouped: view.model.groupBy !== "none"
                                    && view.model.count <= groupedCellCap
    readonly property bool cappedOut: view.model.groupBy !== "none"
                                      && view.model.count > groupedCellCap
    // Scroll-edge reads the VISIBLE layout (batch697
    // testing694 F4/F5): grouped scrolls this Flickable,
    // not the hidden GridView.
    readonly property bool scrolledTop: grouped && flick.contentY > 2
    property alias flickItem: flick
    property bool flickInteractive: true
    // Narrow panes shrink the cell to fit instead of clipping
    // the single column (batch704 F10); below 72px the
    // Flickable pans horizontally instead.
    readonly property int effectiveItemWidth:
        Math.max(72, Math.min(itemWidth, flick.width))
    readonly property int perRow: Math.max(1,
        Math.floor((flick.width + cellSpacing)
                   / (effectiveItemWidth + cellSpacing)))
    readonly property int headerHeight: 24
    property var sectionsData: []
    property var sectionOffsets: []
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
    property int sectionsRevision: 0
    property int pendingEnsureRow: -1
    property string pendingReason: ""
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    // Sections live in a ListModel diffed in place (batch704
    // F2): replacing a JS array model destroyed and recreated
    // every section/cell delegate on each search keystroke or
    // tag edit (thumbnails re-decoded, hover/drag state lost,
    // contentY clamped mid-scroll). Unchanged sections keep
    // their delegates; cells re-read entryForRow on revision.
    ListModel { id: sectionModel }
    function scheduleRefresh(reason) {
        if (reason === "path") pendingReason = "path"
        else if (pendingReason.length === 0) pendingReason = reason
        refreshTimer.restart()
    }
    // Coalesce the back-to-back signal burst of one reload
    // into a single refresh (batch704 F2).
    Timer { id: refreshTimer; interval: 16
        onTriggered: root.doRefresh() }
    function doRefresh() {
        const reason = pendingReason; pendingReason = ""
        const anchor = (grouped && reason !== "path")
                       ? anchorRow() : -1
        const anchorOffset = anchor >= 0
            ? flick.contentY - rowGeometry(anchor).y : 0
        const next = grouped ? view.model.groupSections() : []
        sectionsData = next
        for (let i = 0; i < next.length; ++i) {
            const s = next[i]
            if (i < sectionModel.count) {
                const cur = sectionModel.get(i)
                if (cur.label !== s.label || cur.start !== s.start
                        || cur.count !== s.count)
                    sectionModel.set(i, { label: s.label,
                                          start: s.start,
                                          count: s.count })
            } else sectionModel.append({ label: s.label,
                                         start: s.start,
                                         count: s.count })
        }
        while (sectionModel.count > next.length)
            sectionModel.remove(sectionModel.count - 1)
        sectionsRevision++
        relayout()
        if (reason === "path") flick.contentY = 0
        else if (anchor >= 0) {
            const g = rowGeometry(anchor)
            if (g) Qt.callLater(() => {
                flick.contentY = clampY(g.y + anchorOffset) })
        }
        if (pendingEnsureRow >= 0) {
            const row = pendingEnsureRow; pendingEnsureRow = -1
            Qt.callLater(() => ensureVisible(row))
        }
    }
    function refreshSections() { scheduleRefresh("refresh") }
    onViewChanged: scheduleRefresh("path")
    onGroupedChanged: {
        scheduleRefresh("group")
        // Cap swap anchor (batch704 F1): keep the selected
        // (or first visible) row on screen in whichever
        // layout takes over, instead of each layout keeping
        // its own stale contentY.
        const sel = view.selectedRows.length > 0
                    ? view.selectedRows[0] : -1
        if (cappedOut && fallbackGrid && sel >= 0)
            Qt.callLater(() => fallbackGrid.positionViewAtIndex(
                             sel, GridView.Contain))
        else if (grouped && sel >= 0)
            pendingEnsureRow = sel
    }
    Component.onCompleted: doRefresh()
    Connections { target: root.view.model as QtObject
        function onGroupChanged() { root.scheduleRefresh("group") }
        function onPathChanged() { root.scheduleRefresh("path") }
        function onSortChanged() { root.scheduleRefresh("sort") }
        function onFilterChanged() { root.scheduleRefresh("filter") }
        function onTagsChanged() { root.scheduleRefresh("tags") }
        function onEntriesReordered() { root.scheduleRefresh("reorder") } }

    // Deterministic section geometry (batch704 F3/F7): the
    // header height is fixed, so every cell's y is computable
    // without walking the delegate tree (the old tree walk
    // recursed up to 800 cells per arrow step and returned
    // null before relayout, losing the selection below fold).
    function relayout() {
        let offsets = []; let y = 0
        for (let i = 0; i < sectionsData.length; ++i) {
            offsets.push(y)
            const rows = Math.ceil(sectionsData[i].count / perRow)
            y += headerHeight + 8
                 + rows * itemHeight + (rows - 1) * cellSpacing
                 + 18
        }
        sectionOffsets = offsets
    }
    onPerRowChanged: relayout()
    function clampY(y) {
        return Math.max(0, Math.min(
            Math.max(0, flick.contentHeight - flick.height), y))
    }
    function rowGeometry(row) {
        for (let i = 0; i < sectionsData.length; ++i) {
            const s = sectionsData[i]
            if (row >= s.start && row < s.start + s.count) {
                const idx = row - s.start
                const rowInSection = Math.floor(idx / perRow)
                return { section: i, indexInSection: idx,
                         col: idx % perRow,
                         firstRow: rowInSection === 0,
                         y: (sectionOffsets[i] || 0) + headerHeight
                            + 8 + rowInSection
                              * (itemHeight + cellSpacing),
                         headerY: sectionOffsets[i] || 0 }
            }
        }
        return null
    }
    function anchorRow() {
        for (let i = 0; i < sectionsData.length; ++i) {
            const s = sectionsData[i]
            const g = rowGeometry(s.start + s.count - 1)
            if (g && g.y + itemHeight > flick.contentY) {
                const first = rowGeometry(s.start)
                if (flick.contentY <= first.y) return s.start
                const r = Math.floor((flick.contentY - first.y)
                                     / (itemHeight + cellSpacing))
                return Math.min(s.start + s.count - 1,
                                s.start + r * perRow)
            }
        }
        return -1
    }
    function cellNearViewport(sectionIndex, indexInSection) {
        if (sectionIndex >= sectionOffsets.length) return true
        const y = sectionOffsets[sectionIndex] + headerHeight + 8
                  + Math.floor(indexInSection / perRow)
                    * (itemHeight + cellSpacing)
        const buffer = (itemHeight + cellSpacing) * 2
        return y + itemHeight > flick.contentY - buffer
               && y < flick.contentY + flick.height + buffer
    }
    // Visual vertical movement (batch704 F4): Down from a
    // section's incomplete last row goes to the same column
    // of the next section's first row (clamped), never a
    // blind +stride into the wrong column; Up mirrors it.
    function verticalTarget(row, dir) {
        for (let i = 0; i < sectionsData.length; ++i) {
            const s = sectionsData[i]
            if (row < s.start || row >= s.start + s.count) continue
            const idx = row - s.start; const col = idx % perRow
            if (dir > 0) {
                if (idx + perRow < s.count) return row + perRow
                if (i + 1 < sectionsData.length) {
                    const n = sectionsData[i + 1]
                    return n.start + Math.min(
                        col, Math.min(perRow, n.count) - 1)
                }
                return row
            }
            if (idx - perRow >= 0) return row - perRow
            if (i > 0) {
                const p = sectionsData[i - 1]
                const lastRow = p.start
                    + Math.floor((p.count - 1) / perRow) * perRow
                return lastRow + Math.min(
                    col, p.start + p.count - 1 - lastRow)
            }
            return row
        }
        return row
    }
    function selectGroup(start, count) {
        let rows = []
        for (let i = 0; i < count; ++i) rows.push(start + i)
        view.paneActivated()
        view.selectedRows = rows
        view.selectionChanged(rows)
    }
    // Arrow-stepping in grouped mode: keep the cell (and, for
    // a section's first row, its group header) on screen;
    // glide unless Reduce Motion (batch704 F3).
    NumberAnimation { id: scrollAnim; target: flick
        property: "contentY"; duration: 180
        easing.type: Easing.OutCubic }
    Connections { target: flick
        function onMovementStarted() { scrollAnim.stop() } }
    function ensureVisible(row) {
        if (!grouped) return
        const g = rowGeometry(row)
        if (!g) { pendingEnsureRow = row; scheduleRefresh("ensure")
                  return }
        const top = g.firstRow ? g.headerY : g.y - 8
        let target = flick.contentY
        if (top < flick.contentY) target = clampY(top)
        else if (g.y + itemHeight > flick.contentY + flick.height)
            target = clampY(g.y + itemHeight - flick.height + 8)
        if (target === flick.contentY) return
        if (Theme.reduceMotion) flick.contentY = target
        else { scrollAnim.from = flick.contentY
               scrollAnim.to = target; scrollAnim.restart() }
    }
    // Drag edge autoscroll (batch704 F6): dragging to a folder
    // section below the fold used to require drop, scroll,
    // re-drag. Pointer near the top/bottom edge scrolls;
    // Reduce Motion gets a slower constant step, no ramp.
    HoverHandler { id: edgeHover }
    Timer { id: autoscrollTimer; interval: 16; repeat: true
        running: root.grouped && root.view.dragging
                 && edgeHover.hovered
        onTriggered: {
            const y = edgeHover.point.position.y
            const zone = 48
            let step = 0
            if (y < zone) step = -(zone - y)
            else if (y > root.height - zone)
                step = y - (root.height - zone)
            if (step === 0) return
            const capped = Theme.reduceMotion
                ? Math.sign(step) * 6
                : Math.max(-14, Math.min(14, step * 0.35))
            flick.contentY = root.clampY(flick.contentY + capped)
        } }
    Flickable {
        id: flick
        anchors.fill: parent; anchors.margins: 20; clip: true
        visible: root.grouped
        interactive: root.flickInteractive && !root.view.dragging
        contentWidth: Math.max(width, root.effectiveItemWidth)
        contentHeight: col.implicitHeight
        // Reduce Motion: no overshoot/momentum runaway
        // (batch704 F9); Finder rubber-band otherwise.
        boundsBehavior: Theme.reduceMotion
            ? Flickable.StopAtBounds : Flickable.DragAndOvershootBounds
        maximumFlickVelocity: Theme.reduceMotion ? 1200 : 2500
        flickDeceleration: Theme.reduceMotion ? 3000 : 1500
        // Shift-wheel pans horizontally when the pane is too
        // narrow for one cell (batch704 F9/F10).
        WheelHandler { acceptedModifiers: Qt.ShiftModifier
            onWheel: event => {
                flick.contentX = Math.max(0, Math.min(
                    Math.max(0, flick.contentWidth - flick.width),
                    flick.contentX - event.angleDelta.y / 2))
                event.accepted = true } }
        // Gap/header right-click reaches the background menu
        // (batch704 F5): the Flickable used to sit above the
        // views' z:-1 background area and swallow it.
        MouseArea { width: flick.width; height: col.implicitHeight
            z: -1; acceptedButtons: Qt.RightButton
            onClicked: mouse => {
                const p = mapToItem(null, mouse.x, mouse.y)
                root.view.backgroundContext(p.x, p.y) } }
        // ColumnLayout, not Column: a plain Column positioner
        // inside a Flickable does not reflow Repeater delegates
        // whose width binds to the column (sections overlapped
        // their headers, verified in a qmltest harness).
        ColumnLayout { id: col; width: flick.width; spacing: 18
            Repeater { model: sectionModel
                delegate: ColumnLayout {
                    id: sec
                    required property string label
                    required property int start
                    required property int count
                    required property int index
                    Layout.fillWidth: true; spacing: 8
                    Item { Layout.fillWidth: true
                        Layout.preferredHeight: root.headerHeight
                        Accessible.role: Accessible.Heading
                        Accessible.name: qsTr("%1, %n item(s)",
                                              "", sec.count)
                                             .arg(sec.label)
                        RowLayout { anchors.fill: parent; spacing: 6
                            Text { id: headerLabel
                                text: sec.label
                                // User-controlled tag/kind
                                // labels are literal, never
                                // markup (batch704 F8).
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                horizontalAlignment:
                                    Qt.application.layoutDirection
                                        === Qt.RightToLeft
                                    ? Text.AlignRight : Text.AlignLeft
                                leftPadding: 4; rightPadding: 4
                                Layout.maximumWidth:
                                    Math.max(40, parent.width - 90)
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                font.weight: Font.DemiBold }
                            Text { text: qsTr("%n item(s)", "",
                                              sec.count)
                                textFormat: Text.PlainText
                                color: Theme.muted
                                font.family: Theme.font
                                font.pixelSize: Theme.subhead }
                            Item { Layout.fillWidth: true } }
                        Rectangle { anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1; color: Theme.separator }
                        HoverHandler { id: headerHover }
                        Rectangle { visible: headerHover.hovered
                                             && headerLabel.truncated
                            z: 20; y: parent.height + 2
                            width: Math.min(flick.width,
                                            tipText.implicitWidth + 16)
                            height: tipText.implicitHeight + 10
                            radius: 6; color: Theme.grouped
                            border.width: 1
                            border.color: Theme.hairline
                            Text { id: tipText
                                anchors.centerIn: parent
                                text: sec.label
                                textFormat: Text.PlainText
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: Theme.subhead } }
                        MouseArea { anchors.fill: parent
                            acceptedButtons: Qt.LeftButton
                                | Qt.RightButton | Qt.MiddleButton
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton) {
                                    root.view.paneActivated()
                                    const p = mapToItem(null,
                                                        mouse.x,
                                                        mouse.y)
                                    root.view.backgroundContext(
                                        p.x, p.y)
                                } else root.selectGroup(sec.start,
                                                        sec.count)
                            } } }
                    Flow { Layout.fillWidth: true
                        spacing: root.cellSpacing
                        layoutDirection:
                            Qt.application.layoutDirection
                        // Explicit height from the row count:
                        // the layout needs it before the Flow
                        // has laid its cells out.
                        readonly property int rows: Math.ceil(
                            sec.count / root.perRow)
                        Layout.preferredHeight:
                            rows * root.itemHeight
                            + (rows - 1) * root.cellSpacing
                        Repeater { model: sec.count
                            delegate: Loader {
                                required property int index
                                readonly property int cellIndex: index
                                width: root.effectiveItemWidth
                                height: root.itemHeight
                                // Windowed instantiation
                                // (batch704 F7): only cells
                                // near the viewport decode
                                // thumbnails / join the AT
                                // tree; placeholders keep the
                                // Flow geometry exact.
                                active: root.cellNearViewport(
                                            sec.index, index)
                                sourceComponent: FileGridCell {
                                    // Revision read: a tag edit
                                    // or reorder refreshes
                                    // sections and must re-read
                                    // every row map.
                                    property var entry: {
                                        root.sectionsRevision
                                        return root.view.model
                                            .entryForRow(sec.start
                                                         + cellIndex) }
                                    view: root.view
                                    row: sec.start + cellIndex
                                    groupLabel: sec.label
                                    name: entry.name || ""
                                    displayName: entry.displayName
                                                 || entry.name || ""
                                    path: entry.path || ""
                                    isDir: entry.isDir || false
                                    isImage: entry.isImage || false
                                    suffix: entry.suffix || ""
                                    kind: entry.kind || ""
                                    tags: entry.tags || []
                                    iconUrl: entry.iconUrl || ""
                                    width: root.effectiveItemWidth
                                    height: root.itemHeight
                                    thumbHeight: root.thumbHeight
                                    iconSize: root.iconSize
                                    contentMargin: root.contentMargin
                                    contentSpacing:
                                        root.contentSpacing
                                    imageFillMode: root.imageFillMode
                                    sourceWidth: root.sourceWidth
                                    sourceHeight: root.sourceHeight
                                } } } } } }
        }
    }
    // Empty grouped folder (batch704 F10): parents only show
    // "No matches" under a filter, so an unfiltered empty
    // folder rendered a blank Flickable.
    Text { anchors.centerIn: parent
        visible: root.grouped && root.view.model.count === 0
                 && root.view.model.filter.length === 0
        text: qsTr("This folder is empty")
        textFormat: Text.PlainText
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.fontSize }
    // Cap notice (batch704 F1): grouping stays checked in the
    // menu above the cap, so say plainly why headers are gone
    // instead of reading as grouping broken. Content surface
    // stays pure/opaque; this is a grouped-token pill on it.
    Rectangle { visible: root.cappedOut; z: 10
        anchors.top: parent.top; anchors.topMargin: 8
        anchors.left: parent.left; anchors.leftMargin: 12
        anchors.right: parent.right; anchors.rightMargin: 12
        height: 30; radius: 8
        color: Theme.grouped
        border.width: 1; border.color: Theme.hairline
        Accessible.role: Accessible.StaticText
        Accessible.name: noticeText.text
        Text { id: noticeText; anchors.centerIn: parent
            width: parent.width - 16
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: qsTr("Group headers are hidden for folders "
                       + "over %1 items — items stay in "
                       + "group order").arg(root.groupedCellCap)
            textFormat: Text.PlainText
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead } }
}
