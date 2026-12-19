import QtQuick
// One grouped-list row: label + optional detail left, control right,
// hairline separator (suppressed on the last row via `last`).
Item {
    id: root
    property string label: ""; property string detail: ""; property bool last: false
    default property alias control: controlSlot.children
    readonly property bool isSettingsRow: true
    readonly property bool _hasDetail: root.detail.length > 0
    // Label/detail share one width expr (both re-ran it per resize
    // in hundred-row Settings lists).
    readonly property real _textW: Math.max(0,
        controlSlot.x - Theme.rowInset - Theme.space12)
    // Arrow nav: Up/Down from a focused control (keys the control
    // does not consume propagate here) moves to the same control
    // slot of the neighbouring row. Rows are not Tab stops.
    function _firstFocusable(item) {
        if (!item || !item.visible || item.opacity <= 0)
            return null
        if (item.activeFocusOnTab && item.enabled !== false
                && item.width > 0 && item.height > 0)
            return item
        var kids = item.children
        for (var i = 0; i < kids.length; ++i) {
            var hit = root._firstFocusable(kids[i])
            if (hit) return hit
        }
        return null
    }
    function _moveRow(dir) {
        if (!root.parent) return false
        // Scan outward from self and stop at the first focusable
        // neighbour: the old pass ran _firstFocusable (a recursive
        // subtree walk) on EVERY row above self per arrow key --
        // hundreds of walks in a long Settings pane. Label-only
        // rows are still skipped, not a dead end.
        var kids = root.parent.children
        var self = -1
        for (var i = 0; i < kids.length; ++i)
            if (kids[i] === root) { self = i; break }
        if (self < 0) return false
        for (var j = self + dir; j >= 0 && j < kids.length; j += dir) {
            var c = kids[j]
            if (!c.isSettingsRow || !c.visible) continue
            var target = c._firstFocusable(c)
            if (target) { target.forceActiveFocus(); return true }
        }
        return false
    }
    // One key handler (was two).
    Keys.onPressed: event => {
        // Boundary rows leave the key unaccepted so the pane
        // scroller still gets Up/Down at the list ends.
        if (event.key === Qt.Key_Up) {
            if (root._moveRow(-1)) event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            if (root._moveRow(1)) event.accepted = true
        }
    }
    width: parent && isFinite(parent.width)
           ? Math.max(0, parent.width) : 520
    // Row label/detail as one AT group: the control alone
    // ("On", a picker value) carried no row context.
    Accessible.role: Accessible.Grouping
    Accessible.name: root._hasDetail
        ? root.label + ". " + root.detail : root.label
    implicitHeight: root._hasDetail ? Theme.rowHeightDetail : Theme.rowHeight
    // Label/detail anchored directly (no Column layout object per
    // row -- Settings lists carry hundreds of these). With detail,
    // the pair centres as a block: label sits 8px above centre,
    // detail 8px below, matching the old Column spacing:1 layout.
    // x/y/width, not five anchors per text in hundred-row lists.
    Text { x: Theme.rowInset
           width: root._textW
           y: (root.height - height) / 2 + (root._hasDetail ? -8 : 0)
           // Empty label carries no text (detail precedent).
           text: root.label.length > 0 ? root.label : ""
           color: Theme.text; font.family: Theme.font
           font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
    // Detail direct, visible+text gated: Loader+Text was two
    // objects in every one of hundreds of Settings rows; a hidden
    // detail carries no text, so no layout/elide work.
    Text { visible: root._hasDetail
        x: Theme.rowInset
        width: root._textW
        y: (root.height - height) / 2 + 8
        text: root._hasDetail ? root.detail : ""; color: Theme.muted
        font.family: Theme.font; font.pixelSize: Theme.subhead
        elide: Text.ElideRight }
    Row { id: controlSlot
          // A wider-than-row control pushed x negative and
          // spilled off the card's left edge; pin inside.
          x: Math.max(Theme.rowInset,
                      root.width - width - Theme.rowInset)
          y: (root.height - height) / 2; spacing: 8 }
    // Separator: direct rect (most rows show it; Loader+rect was
    // two objects per row in hundred-row Settings lists).
    Rectangle { visible: !root.last
        x: Theme.rowInset; y: root.height - Theme.hairlineWidth
        width: Math.max(0, root.width - Theme.rowInset)
        height: Theme.hairlineWidth; color: Theme.separator }
}
