import QtQuick
// One grouped-list row: label + optional detail left, control right,
// hairline separator (suppressed on the last row via `last`).
Item {
    id: root
    property string label: ""; property string detail: ""; property bool last: false
    default property alias control: controlSlot.children
    readonly property bool isSettingsRow: true
    readonly property bool _hasDetail: root.detail.length > 0
    // Arrow nav: Up/Down from a focused control (keys the control
    // does not consume propagate here) moves to the same control
    // slot of the neighbouring row. Rows are not Tab stops.
    function _firstFocusable(item) {
        if (!item) return null
        if (item.activeFocusOnTab && item.visible && item.enabled !== false)
            return item
        var kids = item.children
        for (var i = 0; i < kids.length; ++i) {
            var hit = root._firstFocusable(kids[i])
            if (hit) return hit
        }
        return null
    }
    function _moveRow(dir) {
        if (!root.parent) return
        // Single pass, no row array alloc per arrow key.
        var prev = null, next = null, seenSelf = false
        var kids = root.parent.children
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i]
            if (!c.isSettingsRow || !c.visible) continue
            if (c === root) seenSelf = true
            else if (!seenSelf) prev = c
            else if (!next) { next = c; break }
        }
        var row = dir < 0 ? prev : next
        if (!row) return
        var target = row._firstFocusable(row)
        if (target) target.forceActiveFocus()
    }
    // One key handler (was two).
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Up) root._moveRow(-1)
        else if (event.key === Qt.Key_Down) root._moveRow(1)
        else return
        event.accepted = true
    }
    width: parent ? parent.width : 520
    implicitHeight: root._hasDetail ? Theme.rowHeightDetail : Theme.rowHeight
    // Label/detail anchored directly (no Column layout object per
    // row -- Settings lists carry hundreds of these). With detail,
    // the pair centres as a block: label sits 8px above centre,
    // detail 8px below, matching the old Column spacing:1 layout.
    Text { anchors.left: parent.left; anchors.leftMargin: Theme.rowInset
           anchors.right: controlSlot.left; anchors.rightMargin: Theme.space12
           anchors.verticalCenter: parent.verticalCenter
           anchors.verticalCenterOffset: root._hasDetail ? -8 : 0
           text: root.label; color: Theme.text; font.family: Theme.font
           font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
    // Detail direct, visible+text gated: Loader+Text was two
    // objects in every one of hundreds of Settings rows; a hidden
    // detail carries no text, so no layout/elide work.
    Text { visible: root._hasDetail
        anchors.left: parent.left; anchors.leftMargin: Theme.rowInset
        anchors.right: controlSlot.left; anchors.rightMargin: Theme.space12
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 8
        text: root._hasDetail ? root.detail : ""; color: Theme.muted
        font.family: Theme.font; font.pixelSize: Theme.subhead
        elide: Text.ElideRight }
    Row { id: controlSlot; anchors.right: parent.right; anchors.rightMargin: Theme.rowInset
          anchors.verticalCenter: parent.verticalCenter; spacing: 8 }
    // Separator: direct rect (most rows show it; Loader+rect was
    // two objects per row in hundred-row Settings lists).
    Rectangle { visible: !root.last
        // Inset BOTH sides to the label/control columns (was
        // left-inset, right-flush -- asymmetric, 10 C13).
        x: Theme.rowInset; y: root.height - Theme.hairlineWidth
        width: root.width - Theme.rowInset * 2
        height: Theme.hairlineWidth; color: Theme.separator }
}
