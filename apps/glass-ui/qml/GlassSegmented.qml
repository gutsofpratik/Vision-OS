// NO Bound pragma: Bound+qmlcache segfaulted on hover/press (click audit Dec 20, Qt 6.4 repro; Toggle/Slider precedent).
// qmllint disable unqualified
import QtQuick
// Self-import (GlassIcon/GlassWindow precedent): without it the
// same-module Theme singleton is unresolved to the linter -- every
// Theme.* read warns and Connections{target: Theme} reads as the
// type, flagging the QObject binding. With it: 28 warnings -> 2.
import GlassUI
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
    // enabled is Item.enabled: ancestor disable propagates.
    property string label: ""
    // Always-dark stage (Camera): white pill/labels on a dark
    // track. One appearance contract, so no caller clones the
    // whole control for a black capsule (batch1107 F9).
    property bool appearanceDark: false
    property bool reduceMotion: Theme.reduceMotion
    property bool animationsPaused: false
    signal changed(string value)

    // Equal widths size to the widest label (measured in _syncCells),
    // so the natural size never truncates; a caller-imposed narrower
    // width elides labels inside their cells instead.
    property real _naturalCell: 0
    // Normalised options: a caller binding that transiently yields
    // null / junk entries (async model, cleared picker) must not
    // throw in _count/_index/_syncCell and strand stale cells.
    // Keep only {label, value} objects, coerce both to strings.
    readonly property var _opts: {
        var out = []
        var raw = seg.options
        if (!raw || typeof raw.length !== "number")
            return out
        for (var i = 0; i < raw.length; ++i) {
            var o = raw[i]
            if (!o || typeof o !== "object"
                    || o.value === undefined || o.value === null)
                continue
            out.push({ label: o.label === undefined || o.label === null
                              ? "" : String(o.label),
                       value: String(o.value),
                       enabled: o.enabled !== false })
        }
        return out
    }
    readonly property int _count: seg._opts.length
    // Pill/hover-wash geometry shared: both recomputed the same
    // (segmentedH - segmentedPillH) / 2 + height + radius triple.
    // Geometry from the ACTUAL height: a caller-taller control
    // centres its pill instead of top-aligning it (F5).
    readonly property real _pillH: Math.max(0, Math.min(
        Theme.segmentedPillH,
        (seg.height > 0 ? seg.height : Theme.segmentedH) - 6))
    readonly property real _pillY: ((seg.height > 0 ? seg.height
        : Theme.segmentedH) - seg._pillH) / 2
    readonly property real _pillRadius: seg._pillH / 2
    // Compact natural sizing (video f-0536): cells size to their
    // labels, no 92px floor inflating a toolbar segmented, and
    // one long label cannot widen every cell without bound.
    // Empty options = zero-size, inert (F4/F5).
    implicitWidth: seg._count === 0 ? 0 : seg.equalWidths
        ? seg._count * Math.min(96, seg._naturalCell) + 8
        : segRow.implicitWidth + 8
    implicitHeight: seg._count === 0 ? 0 : Theme.segmentedH
    radius: Theme.radiusCapsule
    // Grey track, lighter pill, NEVER accent/blue (video 13:23).
    color: seg.appearanceDark ? Qt.rgba(1, 1, 1, 0.12)
         : seg.enabled ? Theme.segmentedTrack : Theme.disabledCapsule
    border.width: 1
    border.color: seg.appearanceDark ? Qt.rgba(1, 1, 1, 0.22)
                                     : Theme.hairline
    // Single-option control takes no Tab stop (F4).
    activeFocusOnTab: seg.enabled && seg._count > 1
    Accessible.role: Accessible.List
    Accessible.name: seg.label
    // VoiceOver announces the selected segment, not just the list
    // name; focusable mirrors the Tab gate (Slider/Toggle grammar).
    Accessible.description: seg._index >= 0
        ? seg._opts[seg._index].label : ""
    Accessible.focusable: seg.enabled && seg._count > 0
    // Selected option exposed as the value; press cycles,
    // increment/decrement step (F2: AT could hear, never change).
    Accessible.description: seg._index >= 0
        ? seg._opts[seg._index].label : ""
    Accessible.onPressAction: seg._cycle()
    Accessible.onIncreaseAction: seg._step(1)
    Accessible.onDecreaseAction: seg._step(-1)

    // Index last committed by the user: duplicate values resolve
    // to the segment actually chosen, not always the first (F4).
    // Honoured only while it still matches the bound value, so a
    // refused change falls back to the model's segment.
    property int _committedIndex: -1
    readonly property int _index: {
        if (seg._committedIndex >= 0
                && seg._committedIndex < seg._count
                && seg._opts[seg._committedIndex].value
                   === seg.value)
            return seg._committedIndex
        for (var i = 0; i < seg._count; ++i)
            if (seg._opts[i].value === seg.value)
                return i
        return -1
    }
    function _optionEnabled(i) {
        return i >= 0 && i < seg._count
            && seg._opts[i].enabled !== false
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
    property int _pressedIndex: -1
    property string _typePrefix: ""
    property real _typeAt: 0
    // One cancel path for Esc/disable/hide/options-change (F3):
    // pill springs home, no stale drag state for the next press.
    function _cancelDrag() {
        if (!seg._dragging && seg._pressedIndex < 0)
            return
        seg._dragging = false
        seg._pressedIndex = -1
        seg._retargetPill(false)
        seg._syncHover()
    }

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
        if (!cellItem || cellItem.width <= 0) {
            // Value arrived before delegates laid out (parent
            // onCompleted sets the bound value): pill geometry is
            // meaningless until the Row positions cells. Defer one
            // frame instead of stranding the pill on segment 0 --
            // callers used to paper over this with segSync timers.
            if (seg.visible && seg.width > 8) seg._queueSync()
            return
        }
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
    property bool _queuedJump: true // geometry syncs jump; value syncs spring
    // Reentrancy guard: a sync writes cell widths/labels, which can
    // synchronously change seg.width (implicitWidth-sized parents)
    // or seg.value (caller bindings/handlers) and re-enter sync
    // from onWidthChanged/onValueChanged/onEnabledChanged. Without
    // the guard those nested syncs recurse until the JS stack
    // overflows ("Maximum call stack size exceeded"). Nested
    // requests collapse into ONE queued follow-up sync instead.
    property bool _syncing: false
    function _runSync() {
        seg._syncQueued = false
        var jump = seg._queuedJump
        seg._queuedJump = true
        if (seg._syncing) {
            seg._queueSync(jump)
            return
        }
        seg._syncCells(); seg._retargetPill(jump)
    }
    function _queueSync(jump) {
        if (jump !== false) seg._queuedJump = true
        else if (!seg._syncQueued) seg._queuedJump = false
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
        var optLabel = seg._opts[i].label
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
            var ink = seg.appearanceDark
                ? (item.selected ? "#1c1c20" : "white") : Theme.text
            if (label.color !== ink)
                label.color = ink
            var labelOpacity = !seg._optionEnabled(i) ? 0.35
                : seg.enabled
                ? (item.selected ? 1
                   : Theme.increaseContrast ? 0.85 : 0.65)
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
        if (seg._syncing) {
            seg._queueSync()
            return
        }
        seg._syncing = true
        seg._syncCellsNow()
        seg._syncing = false
    }
    function _syncCellsNow() {
        var natural = 0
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
        if (seg._syncing) {
            seg._queueSync()
            return
        }
        seg._syncing = true
        seg._syncSelectionNow()
        seg._syncing = false
    }
    function _syncSelectionNow() {
        var prev = seg._syncedIndex
        if (prev === seg._index || prev === -2) {
            seg._syncCellsNow()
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
        var natural = 0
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
                          && seg._optionEnabled(seg._hoverIndex)
                          && (seg._hoverIndex !== seg._index
                              || seg._pressedIndex === seg._hoverIndex)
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
        // Mirrored (RTL): cells lay out right-to-left, so the
        // arithmetic LTR mapping picks the wrong segment; walk
        // the real cell geometry instead.
        if (seg.LayoutMirroring.enabled) {
            for (var m = 0; m < seg._count; ++m) {
                var mc = segRepeater.itemAt(m)
                if (mc && mx >= 4 + mc.x && mx < 4 + mc.x + mc.width)
                    return m
            }
            return -1
        }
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
    // Immediate sync for the common laid-out case, plus a deferred
    // one: a value set before layout (parent onCompleted, sheet
    // opening) retargets against unpositioned cells and no later
    // width change may ever fire to correct the pill.
    onValueChanged: { seg._syncSelection(); seg._retargetPill(false)
                      seg._queueSync(false) }
    onVisibleChanged: {
        if (seg.visible) seg._queueSync()
        else seg._cancelDrag() // hide mid-drag cancels (F3)
    }
    // Resize / option-set / mode changes are geometry swaps, not
    // selection moves: the pill stays glued (jump), never trails
    // behind the cells on its spring.
    onWidthChanged: seg._queueSync()
    onOptionsChanged: {
        seg._cancelDrag() // option set swapped mid-drag (F3)
        seg._syncedIndex = -2 // full repaint: in-place label
        seg._queueSync()      // edits/localisation included (F10)
    }
    onEqualWidthsChanged: seg._queueSync()
    onEnabledChanged: {
        if (!seg.enabled) seg._cancelDrag() // disable mid-drag (F3)
        seg._syncCells()
    }
    Component.onCompleted: { seg._syncCells(); seg._retargetPill(true)
                             seg._queueSync() }
    // Disabled-label alphas differ per appearance; resync on flip
    // only when disabled (enabled alphas are appearance-invariant,
    // so a theme flip used to restyle every segmented for nothing).
    Connections {
        target: Theme
        // Enabled segmented alphas are appearance-invariant: don't
        // even deliver the signal while enabled (the common case).
        function onDarkChanged() { seg._syncCells() }
        // Contrast/transparency flips restyle labels too, not
        // only the bound track/pill colours (F10).
        function onIncreaseContrastChanged() { seg._syncCells() }
        function onReduceTransparencyChanged() { seg._syncCells() }
    }

    Rectangle { // hover / pressed wash under the pill
        id: hoverWash
        y: seg._pillY
        height: seg._pillH
        radius: seg._pillRadius
        color: segArea.pressed ? Theme.sidebarSelection : Theme.hover
        visible: false
    }
    // No offset shadow stack on the pill (Dec 24 removal):
    // the hairline rim alone lifts it from the track (F8).
    Rectangle {
        id: pill
        x: seg._pillX.value
        width: seg._pillW.value
        y: seg._pillY
        height: seg._pillH
        radius: seg._pillRadius
        color: seg.appearanceDark ? "white"
             : seg.enabled ? Theme.segmentedPill
                           : Theme.segmentedPillDisabled
        border.width: 1
        border.color: Theme.hairline
        visible: seg._index >= 0 && seg.width > 8
        // No color Behavior: pill colour only flips on enabled/theme
        // (rare, instant on mac like the track); the animation object
        // sat idle in every segmented for its whole life.
    }
    Row {
        id: segRow
        anchors.fill: parent
        anchors.margins: 4
        spacing: 0
        clip: true // cells never spill outside the capsule (F5)
        Repeater {
            id: segRepeater
            model: seg._opts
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
                property real implicitCellWidth: 0
                width: 0
                height: seg._pillH
                Text {
                    id: cellText
                    anchors.centerIn: parent
                    elide: Text.ElideRight
                    // Labels are data, never markup: a "<font...>"
                    // label must render (and announce) literally.
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.text
                    opacity: 0.65
                    font.family: Theme.font
                    font.pixelSize: Theme.callout
                }
                Rectangle { // left separator, driven by _syncCells
                    width: 1
                    height: 14
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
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
        anchors.fill: parent
        anchors.margins: -3
        visible: seg.activeFocus && seg.enabled
        radius: Theme.radiusCapsule + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.focusRing
    }

    // Full name on hover only when the label actually elides (F5).
    GlassTooltip {
        text: seg._hoverIndex >= 0
              ? seg._opts[seg._hoverIndex].label : ""
        shown: seg._hoverIndex >= 0 && seg.enabled
               && segRepeater.itemAt(seg._hoverIndex) !== null
               && segRepeater.itemAt(seg._hoverIndex).children[0]
                      .truncated
    }
    MouseArea {
        id: segArea
        anchors.fill: parent
        preventStealing: true // Flickable panes must not eat the click
        // Right/middle swallowed here, never fall through to a
        // context menu underneath the toolbar (F7).
        // Wheel deliberately passes through: pane scrolling over
        // a toolbar segmented is mac behaviour (F7).
        acceptedButtons: Qt.LeftButton | Qt.RightButton
                         | Qt.MiddleButton
        enabled: seg.enabled
        hoverEnabled: seg.enabled // no hover delivery while disabled
        cursorShape: Qt.ArrowCursor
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
            if (mouse.button !== Qt.LeftButton || seg._count === 0)
                return // swallowed, no focus steal (F4/F7)
            Theme.noteMouseFocus()
            seg.forceActiveFocus()
            pressX = mouse.x
            seg._dragging = false
            seg._dragX = pill.x
            seg._dragPillW = pill.width
            seg._hoverIndex = seg._indexAt(mouse.x)
            seg._pressedIndex = seg._hoverIndex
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
            // Drag gate is the PRESS origin on the selected pill,
            // not wherever the pointer has flicked to (F3).
            if (!seg._dragging && Math.abs(mouse.x - pressX) > 4
                    && seg._pressedIndex === seg._index
                    && seg._index >= 0) {
                seg._dragging = true
                seg._syncHover()
            }
            if (seg._dragging) {
                // Pill tracks 1:1, clamped inside the capsule.
                var nx = Math.max(4, Math.min(
                    seg.width - 4 - seg._dragPillW,
                    seg._dragX + (mouse.x - pressX)))
                seg._pillX.jumpTo(nx)
            }
        }
        onReleased: mouse => {
            seg._pressedIndex = -1
            if (mouse.button !== Qt.LeftButton)
                return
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
                    // Mirrored: segment 0 sits at the right edge.
                    var rawIdx = seg.LayoutMirroring.enabled
                        ? Math.floor((seg.width - 4 - centre)
                                     / seg._cellWidth)
                        : Math.floor((centre - 4) / seg._cellWidth)
                    seg._select(Math.max(0, Math.min(seg._count - 1,
                                                     rawIdx)))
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
        onCanceled: seg._cancelDrag()
    }
    // Commit is iterative, never recursive: assigning seg.value
    // fires onValueChanged synchronously, and a caller's changed()
    // handler may legitimately redirect the selection (call
    // _select/_step again, or set a bound property that feeds
    // back). Nested commits queue as _pendingSelect and run in
    // this loop; a handler that ping-pongs forever is capped
    // instead of overflowing the JS stack.
    property bool _committing: false
    property int _pendingSelect: -1
    function _select(index) {
        // Guard here, not just in the MouseArea: keyboard input must
        // not commit while disabled (focus can outlive enabled).
        if (!seg.enabled || !seg._optionEnabled(index))
            return
        if (seg._committing) {
            seg._pendingSelect = index
            return
        }
        seg._committing = true
        var next = index
        for (var hops = 0; next >= 0 && hops < 8; ++hops) {
            seg._pendingSelect = -1
            if (seg.enabled && seg._optionEnabled(next)) {
                var v = seg._opts[next].value
                // Emit only, NEVER assign seg.value: assigning
                // destroyed the caller's `value: win.x` binding
                // (batch1107 F1). Caller owns the model.
                if (v !== seg.value || next !== seg._index) {
                    seg._committedIndex = next
                    seg.changed(v)
                }
            }
            next = seg._pendingSelect
        }
        if (next >= 0)
            console.warn("GlassSegmented: selection redirect loop"
                         + " capped at 8 hops, dropping", next)
        seg._pendingSelect = -1
        seg._committing = false
        seg._retargetPill(false)
    }
    function _step(dir) {
        // Clamp at the ends, skip disabled segments (F9).
        var i = seg._index < 0 ? (dir > 0 ? -1 : seg._count)
                               : seg._index
        for (i += dir; i >= 0 && i < seg._count; i += dir)
            if (seg._optionEnabled(i)) {
                seg._select(i)
                return
            }
    }
    function _cycle() { // AT press / Space / Return (F2/F6)
        if (!seg.enabled || seg._count === 0)
            return
        for (var k = 1; k <= seg._count; ++k) {
            var i = (seg._index + k) % seg._count
            if (seg._optionEnabled(i)) {
                seg._select(i)
                return
            }
        }
    }
    function _typeAhead(text) {
        var now = Date.now()
        seg._typePrefix = now - seg._typeAt > 800
            ? text : seg._typePrefix + text
        seg._typeAt = now
        for (var k = 1; k <= seg._count; ++k) {
            var i = (seg._index + k) % seg._count
            if (seg._optionEnabled(i)
                    && seg._opts[i].label.toLowerCase()
                       .indexOf(seg._typePrefix) === 0) {
                seg._select(i)
                return
            }
        }
    }
    // One key handler (was five).
    onActiveFocusChanged: if (seg.activeFocus) Theme.noteFocusArrival()
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        // Esc cancels a pill drag, nothing else (F3).
        if (event.key === Qt.Key_Escape && seg._dragging)
            seg._cancelDrag()
        // Arrows mirror under RTL; Up/Down left to the pane's
        // scrolling, never hijacked here (F6).
        else if (event.key === Qt.Key_Left)
            seg._step(LayoutMirroring.enabled ? 1 : -1)
        else if (event.key === Qt.Key_Right)
            seg._step(LayoutMirroring.enabled ? -1 : 1)
        else if (event.key === Qt.Key_Home) {
            for (var h = 0; h < seg._count; ++h)
                if (seg._optionEnabled(h)) { seg._select(h); break }
        } else if (event.key === Qt.Key_End) {
            for (var e = seg._count - 1; e >= 0; --e)
                if (seg._optionEnabled(e)) { seg._select(e); break }
        }
        else if (event.key === Qt.Key_Space
                 || event.key === Qt.Key_Return
                 || event.key === Qt.Key_Enter)
            seg._cycle()
        else if (event.text.length === 1
                 && event.text.trim().length === 1
                 && !(event.modifiers
                      & (Qt.ControlModifier | Qt.AltModifier
                         | Qt.MetaModifier)))
            seg._typeAhead(event.text.toLowerCase())
        else
            return
        event.accepted = true
    }
    function stepForTest(dtMs) {
        seg._pillX.stepForTest(dtMs)
        seg._pillW.stepForTest(dtMs)
    }

}
