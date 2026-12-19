pragma ComponentBehavior: Bound
import QtQuick
// GlassSegmented: canonical control (formerly Team8Segmented, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
// Mac grammar: grey-white selected pill on a translucent track,
// hairline separators between unselected segments, hover wash on the
// segment under the pointer, labels elide inside their cell instead
// of overflowing the capsule. Disabled desaturates (grey track/pill,
// dimmed-but-legible labels) rather than fading the whole control.
Rectangle {
    id: seg
    property var options: []        // [{label, value}, ...]
    property string value: ""
    property bool equalWidths: true
    // enabled is Item.enabled (no shadow property): a
    // disabled ancestor greys + deactivates this control
    // too; the shadow stayed true inside disabled
    // subtrees and Tab+Space still fired.
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    property bool animationsPaused: false
    signal changed(string value)

    // Equal widths size to the widest label (measured in _syncCells),
    // so the natural size never truncates; a caller-imposed narrower
    // width elides labels inside their cells instead.
    property real _naturalCell: 92
    // Array only: a string options has a length too and built
    // one segment per character with undefined values.
    readonly property int _count: Array.isArray(seg.options)
                                  ? seg.options.length : 0
    // Pill/hover-wash geometry shared: both recomputed the same
    // (segmentedH - segmentedPillH) / 2 + height + radius triple.
    // From actual height: a caller-taller segmented kept the
    // pill glued to the token height, off-centre.
    readonly property real _pillY: Math.max(0,
        (seg.height - Theme.segmentedPillH) / 2)
    readonly property real _pillRadius: Theme.segmentedPillH / 2
    implicitWidth: seg.equalWidths
        ? Math.max(120, seg._count * Math.max(92, seg._naturalCell) + 8)
        : segRow.implicitWidth + 8
    implicitHeight: Theme.segmentedH
    radius: Theme.radiusCapsule
    color: seg.enabled ? Theme.capsule : Theme.disabledCapsule
    border.width: 1
    border.color: Theme.hairline
    activeFocusOnTab: seg.enabled && seg._count > 0
    Accessible.role: Accessible.List
    Accessible.name: seg.label

    // Duplicate values: _index always found the FIRST, so
    // clicking the second identical segment snapped the
    // pill back to the first. Remember the chosen cell;
    // it only wins while its value still matches.
    property int _selIndex: -1
    readonly property int _index: {
        if (seg._selIndex >= 0 && seg._selIndex < seg._count
                && seg.options[seg._selIndex]
                && seg.options[seg._selIndex].value === seg.value)
            return seg._selIndex
        for (var i = 0; i < seg._count; ++i)
            if (seg.options[i] && seg.options[i].value === seg.value)
                return i
        return -1
    }
    // Segment geometry is read live from the Repeater delegates
    // (itemAt) — no cached arrays: assigning var arrays from a
    // delegate corrupts Qt 6.4 unbound inline components.
    // Precomputed here: Math.* inside the delegate breaks in an
    // unbound inline component on Qt 6.4 (context-object lookup).
    readonly property real _cellWidth: seg.equalWidths
        ? Math.max(0, seg.width - 8) / Math.max(1, seg._count) : 0
    property bool _dragging: false
    property real _dragX: 0
    property real _dragPillW: 0 // pill width is fixed during a drag
    property int _hoverIndex: -1

    // Pill geometry bound to the springs (drag jumpTo drives it
    // too): was two JS onValueChanged handlers per frame.
    property GlassSpring _pillX: GlassSpring {
        response: Theme.responseSnap; epsilon: 0.05
        reduceMotion: seg.reduceMotion
        paused: seg.animationsPaused
    }
    property GlassSpring _pillW: GlassSpring {
        response: Theme.responseSnap; epsilon: 0.05
        reduceMotion: seg.reduceMotion
        paused: seg.animationsPaused
    }

    function _retargetPill(jump) {
        if (seg._index < 0)
            return
        var cellItem = segRepeater.itemAt(seg._index)
        if (!cellItem)
            return
        var gx = 4 + cellItem.x
        var gw = cellItem.width
        if (jump || seg.reduceMotion) {
            seg._pillX.jumpTo(gx)
            seg._pillW.jumpTo(gw)
        } else if (!seg._dragging) {
            seg._pillX.setTarget(gx)
            seg._pillW.setTarget(gw)
        }
    }
    // Width/options/itemAdded fire in bursts (window resize, one
    // onItemAdded per delegate): coalesce to one sync per frame.
    property bool _syncQueued: false
    function _runSync() {
        seg._syncQueued = false
        seg._syncCells(); seg._retargetPill(true)
    }
    function _queueSync() {
        if (seg._syncQueued) return
        seg._syncQueued = true
        Qt.callLater(seg._runSync) // named: no closure per burst
    }
    // Last index the cells were synced for: a plain selection move
    // only restyles the old/new cells (and their right neighbours'
    // separators) instead of rewriting every label/measure/a11y
    // name in the control on each click or arrow-key step.
    property int _syncedIndex: -2
    function _syncCell(i) {
        var item = segRepeater.itemAt(i)
        if (!item)
            return -1
        var sel = i === seg._index
        if (item.selected !== sel)
            item.selected = sel
        // Label state + a11y name are set imperatively: delegate
        // bindings to cell.selected / cell.modelData.label
        // corrupt the heap on Qt 6.4 unbound inline components
        // (bisected; see DESIGN_ALIGNMENT_ALL.md §9).
        var opt = seg.options[i]
        var optLabel = opt && opt.label !== undefined
                     ? String(opt.label)
                     : (opt && opt.value !== undefined
                        ? String(opt.value) : "")
        var label = item.children[0]
        if (label) {
            if (label.text !== optLabel)
                label.text = optLabel
            // Guarded assignments: _syncCells runs in bursts (resize,
            // theme flip) and rewriting font.weight/opacity/width
            // with the same value still invalidates text layout.
            var weight = item.selected ? Font.DemiBold : Font.Normal
            if (label.font.weight !== weight)
                label.font.weight = weight
            // Measure after the weight is set: DemiBold is wider,
            // measuring first sized the selected cell too narrow.
            var cellImplicit = label.implicitWidth + 22
            if (item.implicitCellWidth !== cellImplicit)
                item.implicitCellWidth = cellImplicit
            // Disabled labels stay legible (>= ~4.3:1 unselected,
            // >= ~5.6:1 selected) instead of a blanket 0.45 fade.
            var labelOpacity = seg.enabled
                ? (item.selected ? 1 : 0.65)
                : item.selected ? (Theme.dark ? 0.72 : 0.62)
                                : (Theme.dark ? 0.58 : 0.55)
            if (label.opacity !== labelOpacity)
                label.opacity = labelOpacity
        }
        if (item.Accessible.name !== optLabel)
            item.Accessible.name = optLabel
        if (item.Accessible.selected !== item.selected)
            item.Accessible.selected = item.selected
        var cellW = seg.equalWidths ? seg._cellWidth
                                    : item.implicitCellWidth
        if (item.width !== cellW)
            item.width = cellW
        if (label) {
            var labelW = Math.max(0, item.width - 16)
            if (label.width !== labelW)
                label.width = labelW
            // Centred imperatively (was anchors.centerIn in the
            // delegate: two anchor lines re-evaluated per resize
            // in every segmented cell).
            var labelX = (item.width - labelW) / 2
            if (label.x !== labelX)
                label.x = labelX
            var labelY = (item.height - label.height) / 2
            if (label.y !== labelY)
                label.y = labelY
        }
        // Separator on the cell's left edge, hidden next to the
        // selected pill (mac segmented grammar).
        var divider = item.children[1]
        if (divider) {
            var dividerVisible = i > 0 && !item.selected
                                 && i - 1 !== seg._index
            if (divider.visible !== dividerVisible)
                divider.visible = dividerVisible
            var dividerOpacity = seg.enabled ? 1 : 0.5
            if (divider.opacity !== dividerOpacity)
                divider.opacity = dividerOpacity
        }
        return item.implicitCellWidth
    }
    function _syncCells() {
        var natural = 92
        for (var i = 0; i < seg._count; ++i) {
            var w = seg._syncCell(i)
            if (w > natural)
                natural = w
        }
        // Guarded: same-value writes still invalidate implicitWidth.
        if (seg._naturalCell !== natural)
            seg._naturalCell = natural
        seg._syncedIndex = seg._index
        seg._syncHover()
    }
    function _syncSelection() {
        var prev = seg._syncedIndex
        if (prev === seg._index || prev === -2) {
            seg._syncCells()
            return
        }
        // Old/new cells change weight/opacity/width; the cell right
        // of each changes separator visibility. Nothing else moves.
        // Unrolled (was an array alloc + indexOf dedupe per move);
        // _syncCell writes are guarded, so an overlap re-sync is
        // already a no-op and needs no dedupe bookkeeping.
        if (prev >= 0 && prev < seg._count) seg._syncCell(prev)
        if (prev + 1 >= 0 && prev + 1 < seg._count
                && prev + 1 !== seg._index) seg._syncCell(prev + 1)
        if (seg._index >= 0 && seg._index < seg._count)
            seg._syncCell(seg._index)
        if (seg._index + 1 >= 0 && seg._index + 1 < seg._count
                && seg._index + 1 !== prev) seg._syncCell(seg._index + 1)
        // Natural width is a max over cached cell widths: rescan
        // the numbers only, no label rewrites or re-measures.
        var natural = 92
        for (var j = 0; j < seg._count; ++j) {
            var item = segRepeater.itemAt(j)
            if (item && item.implicitCellWidth > natural)
                natural = item.implicitCellWidth
        }
        if (seg._naturalCell !== natural)
            seg._naturalCell = natural
        seg._syncedIndex = seg._index
        seg._syncHover()
    }
    function _syncHover() {
        var item = seg._hoverIndex >= 0
                 ? segRepeater.itemAt(seg._hoverIndex) : null
        var washVisible = !!item && seg.enabled && !seg._dragging
                          && seg._hoverIndex !== seg._index
        if (hoverWash.visible !== washVisible)
            hoverWash.visible = washVisible
        if (item) {
            if (hoverWash.x !== 4 + item.x)
                hoverWash.x = 4 + item.x
            if (hoverWash.width !== item.width)
                hoverWash.width = item.width
        }
    }
    function _indexAt(mx) {
        // Equal widths: arithmetic, no delegate walk per hover pixel.
        if (seg.equalWidths && seg._cellWidth > 0) {
            var idx = Math.floor((mx - 4) / seg._cellWidth)
            return idx >= 0 && idx < seg._count ? idx : -1
        }
        for (var i = 0; i < seg._count; ++i) {
            var ci = segRepeater.itemAt(i)
            if (ci && mx >= 4 + ci.x && mx < 4 + ci.x + ci.width)
                return i
        }
        return -1
    }
    onValueChanged: { seg._syncSelection(); seg._retargetPill(false) }
    // Resize / option-set / mode changes are geometry swaps, not
    // selection moves: the pill stays glued (jump), never trails
    // behind the cells on its spring.
    onWidthChanged: seg._queueSync()
    onOptionsChanged: seg._queueSync()
    onEqualWidthsChanged: seg._queueSync()
    onEnabledChanged: {
        // Disabled mid-drag: the MouseArea stops delivering, so
        // without this the pill stayed stranded at the drag x.
        if (!seg.enabled && seg._dragging) {
            seg._dragging = false
            seg._retargetPill(false)
        }
        if (!seg.enabled) {
            seg._hoverIndex = -1
            seg._syncHover()
        }
        seg._syncCells()
    }
    Component.onCompleted: { seg._syncCells(); seg._retargetPill(true) }
    // Disabled-label alphas differ per appearance; resync on flip
    // only when disabled (enabled alphas are appearance-invariant,
    // so a theme flip used to restyle every segmented for nothing).
    Connections {
        target: Theme
        // Enabled segmented alphas are appearance-invariant: don't
        // even deliver the signal while enabled (the common case).
        enabled: !seg.enabled
        function onDarkChanged() { seg._syncCells() }
    }

    Rectangle { // hover / pressed wash under the pill
        id: hoverWash
        y: seg._pillY
        height: Theme.segmentedPillH
        radius: seg._pillRadius
        color: segArea.pressed ? Theme.sidebarSelection : Theme.hover
        visible: false
    }
    Rectangle {
        id: pill
        x: seg._pillX.value
        width: seg._pillW.value
        y: seg._pillY
        height: Theme.segmentedPillH
        radius: seg._pillRadius
        color: seg.enabled ? Theme.segmentedPill : Theme.segmentedPillDisabled
        border.width: 1
        border.color: Theme.hairline
        visible: seg._index >= 0
        // No color Behavior: pill colour only flips on enabled/theme
        // (rare, instant on mac like the track); the animation object
        // sat idle in every segmented for its whole life.
    }
    Row {
        id: segRow
        x: 4; y: 4
        width: parent.width - 8; height: parent.height - 8
        spacing: 0
        Repeater {
            id: segRepeater
            model: Array.isArray(seg.options) ? seg.options : []
            // Delegates are recreated when options change; the
            // onOptionsChanged sync can run before they exist, so
            // resync as each delegate lands.
            onItemAdded: seg._queueSync()
            delegate: Item {
                id: cell
                // NO bindings in this delegate: Qt 6.4 heap
                // corruption in unbound inline components under
                // qmlcache (verified polish8: module build
                // crashed, directory type did not). _syncCells
                // sets text/opacity/weight/width imperatively.
                property bool selected: false
                property real implicitCellWidth: 92
                width: 92
                height: Theme.segmentedPillH
                Text {
                    id: cellText
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.text
                    opacity: 0.65
                    font.family: Theme.font
                    font.pixelSize: Theme.callout
                }
                Rectangle { // left separator, driven by _syncCells
                    width: 1
                    height: 14
                    x: 0
                    y: (Theme.segmentedPillH - 14) / 2
                    color: Theme.separator
                    visible: false
                }
                Accessible.role: Accessible.ListItem
            }
        }
    }
    // Focus ring direct (SidebarItem precedent): Loader creation
    // on focus added a frame of latency to keyboard navigation.
    Rectangle {
        x: -Theme.focusRingOffset; y: -Theme.focusRingOffset
        width: seg.width + Theme.focusRingOffset * 2
        height: seg.height + Theme.focusRingOffset * 2
        visible: seg.activeFocus && seg.enabled && Theme.keyboardFocus
        radius: Theme.radiusCapsule + Theme.focusRingOffset
        color: "transparent"
        border.width: Theme.focusRingWidth
        border.color: Theme.focusRing
    }

    MouseArea {
        id: segArea
        width: parent.width; height: parent.height
        enabled: seg.enabled
        hoverEnabled: seg.enabled // no hover delivery while disabled
        property real pressX: 0
        onEntered: {
            seg._hoverIndex = seg._indexAt(segArea.mouseX)
            seg._syncHover()
        }
        onExited: {
            seg._hoverIndex = -1
            seg._syncHover()
        }
        onPressed: mouse => {
            Theme.keyboardFocus = false
            if (!seg.activeFocus) seg.forceActiveFocus()
            pressX = mouse.x
            seg._dragging = false
            seg._dragX = pill.x
            seg._dragPillW = pill.width
            seg._hoverIndex = seg._indexAt(mouse.x)
            seg._syncHover()
        }
        onPositionChanged: mouse => {
            if (!pressed) {
                // Hover moves fire per pixel; only a segment change
                // restyles the wash.
                var hi = seg._indexAt(mouse.x)
                if (hi !== seg._hoverIndex) {
                    seg._hoverIndex = hi
                    seg._syncHover()
                }
                return
            }
            if (!seg._dragging && Math.abs(mouse.x - pressX) > 4
                    && mouse.x >= pill.x
                    && mouse.x <= pill.x + seg._dragPillW) {
                seg._dragging = true
                seg._syncHover()
            }
            if (seg._dragging) {
                // Pill tracks 1:1, clamped inside the capsule.
                var nx = Math.max(4, Math.min(
                    Math.max(4, seg.width - 4 - seg._dragPillW),
                    seg._dragX + (mouse.x - pressX)))
                seg._pillX.jumpTo(nx)
            }
        }
        onReleased: mouse => {
            // Dragging/clicking out of the control cancels (mac):
            // no commit on release outside the capsule.
            var inside = mouse.x >= 0 && mouse.x <= seg.width
                         && mouse.y >= 0 && mouse.y <= seg.height
            if (seg._dragging) {
                seg._dragging = false
                if (!inside) {
                    seg._retargetPill(false)
                    return
                }
                // Snap to nearest segment centre; commit if changed.
                // Equal widths: nearest centre is arithmetic (same
                // floor as _indexAt, clamped), no delegate walk.
                var centre = pill.x + seg._dragPillW / 2
                if (seg.equalWidths && seg._cellWidth > 0) {
                    seg._select(Math.max(0, Math.min(seg._count - 1,
                        Math.floor((centre - 4) / seg._cellWidth))))
                    return
                }
                var best = seg._index
                var bestDist = 1e9
                for (var i = 0; i < seg._count; ++i) {
                    var ci = segRepeater.itemAt(i)
                    if (!ci)
                        continue
                    var d = Math.abs(4 + ci.x + ci.width / 2 - centre)
                    if (d < bestDist) {
                        bestDist = d
                        best = i
                    }
                }
                seg._select(best)
            } else if (inside) {
                seg._select(seg._indexAt(mouse.x))
            }
        }
        onCanceled: {
            seg._dragging = false
            seg._retargetPill(false)
        }
    }
    function _select(index) {
        // Guard here, not just in the MouseArea: keyboard input must
        // not commit while disabled (focus can outlive enabled).
        if (!seg.enabled || index < 0 || index >= seg._count)
            return false
        var opt = seg.options[index]
        if (!opt || opt.value === undefined)
            return false
        var v = String(opt.value)
        seg._selIndex = index // before value: onValueChanged
                              // syncs selection from _index
        if (v !== seg.value) {
            seg.value = v         // commits frame 1, pill tails
            seg.changed(v)
        }
        seg._retargetPill(false)
        return true
    }
    function _step(dir) {
        if (seg._count === 0)
            return false
        // Skip null/valueless options: landing on one made
        // _select refuse and every further arrow press retry
        // the same dead cell.
        var i = seg._index < 0 ? (dir > 0 ? -1 : seg._count)
                               : seg._index
        for (var n = 0; n < seg._count; ++n) {
            i += dir
            if (i < 0 || i >= seg._count) return false
            var opt = seg.options[i]
            if (opt && opt.value !== undefined)
                return seg._select(i)
        }
        return false
    }
    function _selectEdge(dir) {
        // Home/End landed on a null/valueless first/last
        // option and _select refused, so the key did nothing
        // even with valid options beyond it (_step precedent).
        for (var i = dir > 0 ? 0 : seg._count - 1;
             i >= 0 && i < seg._count; i += dir) {
            var opt = seg.options[i]
            if (opt && opt.value !== undefined)
                return seg._select(i)
        }
        return false
    }
    // One key handler (was five).
    Keys.onPressed: event => {
        Theme.keyboardFocus = true
        if (!seg.enabled) return // focus can outlive enabled;
        // swallowing arrows while disabled trapped keyboard nav
        // Boundary steps stay unaccepted: Up/Down at the first/
        // last segment must reach SettingsRow row-nav instead
        // of dying here.
        var handled = false
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Up)
            handled = seg._step(-1)
        else if (event.key === Qt.Key_Right || event.key === Qt.Key_Down)
            handled = seg._step(1)
        else if (event.key === Qt.Key_Home)
            handled = seg._selectEdge(1)
        else if (event.key === Qt.Key_End)
            handled = seg._selectEdge(-1)
        else
            return
        if (handled) event.accepted = true
    }
    function stepForTest(dtMs) {
        seg._pillX.stepForTest(dtMs)
        seg._pillW.stepForTest(dtMs)
    }

}
