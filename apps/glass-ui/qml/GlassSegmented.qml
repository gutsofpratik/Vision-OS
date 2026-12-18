pragma ComponentBehavior: Bound
import QtQuick
// GlassSegmented: canonical control (formerly Team8Segmented, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
Rectangle {
    id: seg
    property var options: []        // [{label, value}, ...]
    property string value: ""
    property bool equalWidths: true
    property bool enabled: true
    property string label: ""
    property bool reduceMotion: Theme.reduceMotion
    property bool animationsPaused: false
    signal changed(string value)

    implicitWidth: seg.equalWidths
        ? Math.max(120, seg.options.length * 92)
        : segRow.implicitWidth + 8
    implicitHeight: 32
    radius: 16
    color: Theme.capsule
    border.width: 1
    border.color: Theme.hairline
    opacity: seg.enabled ? 1 : 0.45
    activeFocusOnTab: seg.enabled
    Accessible.role: Accessible.List
    Accessible.name: seg.label

    readonly property int _index: {
        for (var i = 0; i < seg.options.length; ++i)
            if (seg.options[i].value === seg.value)
                return i
        return -1
    }
    // Segment geometry is read live from the Repeater delegates
    // (itemAt) — no cached arrays: assigning var arrays from a
    // delegate corrupts Qt 6.4 unbound inline components.
    // Precomputed here: Math.* inside the delegate breaks in an
    // unbound inline component on Qt 6.4 (context-object lookup).
    readonly property real _cellWidth: seg.equalWidths
        ? (seg.width - 8) / Math.max(1, seg.options.length) : 0
    property bool _dragging: false
    property real _dragX: 0

    property GlassSpring _pillX: GlassSpring {
        response: 0.18; epsilon: 0.05
        reduceMotion: seg.reduceMotion
        paused: seg.animationsPaused
        onValueChanged: pill.x = value
    }
    property GlassSpring _pillW: GlassSpring {
        response: 0.18; epsilon: 0.05
        reduceMotion: seg.reduceMotion
        paused: seg.animationsPaused
        onValueChanged: pill.width = value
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
            pill.x = gx
            pill.width = gw
        } else if (!seg._dragging) {
            seg._pillX.setTarget(gx)
            seg._pillW.setTarget(gw)
        }
    }
    function _syncCells() {
        for (var i = 0; i < seg.options.length; ++i) {
            var item = segRepeater.itemAt(i)
            if (!item)
                continue
            item.selected = i === seg._index
            // Label state + a11y name are set imperatively: delegate
            // bindings to cell.selected / cell.modelData.label
            // corrupt the heap on Qt 6.4 unbound inline components
            // (bisected; see DESIGN_ALIGNMENT_ALL.md §9).
            var label = item.children[0]
            if (label) {
                label.text = seg.options[i].label
                item.implicitCellWidth = label.implicitWidth + 22
                label.opacity = item.selected ? 1 : 0.65
                label.font.weight = item.selected
                    ? Font.DemiBold : Font.Normal
            }
            item.Accessible.name = seg.options[i].label
            item.width = seg.equalWidths ? seg._cellWidth
                                         : item.implicitCellWidth
        }
    }
    onValueChanged: { seg._syncCells(); seg._retargetPill(false) }
    onWidthChanged: { seg._syncCells(); seg._retargetPill(false) }
    onOptionsChanged: { seg._syncCells(); seg._retargetPill(false) }
    Component.onCompleted: { seg._syncCells(); seg._retargetPill(true) }

    Rectangle {
        id: pill
        y: 4
        height: 24
        radius: 12
        color: Theme.dark ? Qt.rgba(1, 1, 1, 0.22) : "white"
        border.width: 1
        border.color: Theme.hairline
        visible: seg._index >= 0
    }
    Row {
        id: segRow
        anchors.fill: parent
        anchors.margins: 4
        spacing: 0
        Repeater {
            id: segRepeater
            model: seg.options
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
                height: 24
                Text {
                    id: cellText
                    anchors.centerIn: parent
                    color: Theme.text
                    opacity: 0.65
                    font.family: Theme.font
                    font.pixelSize: Theme.callout
                }
                Accessible.role: Accessible.ListItem
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: 19
        color: "transparent"
        border.width: 2
        border.color: Theme.accent
        visible: seg.activeFocus
    }

    MouseArea {
        anchors.fill: parent
        enabled: seg.enabled
        property real pressX: 0
        onPressed: mouse => {
            seg.forceActiveFocus()
            pressX = mouse.x
            seg._dragging = false
            seg._dragX = pill.x
        }
        onPositionChanged: mouse => {
            if (!pressed)
                return
            if (!seg._dragging && Math.abs(mouse.x - pressX) > 4
                    && mouse.x >= pill.x && mouse.x <= pill.x + pill.width)
                seg._dragging = true
            if (seg._dragging) {
                // Pill tracks 1:1, clamped inside the capsule.
                var nx = Math.max(4, Math.min(seg.width - 4 - pill.width,
                    seg._dragX + (mouse.x - pressX)))
                seg._pillX.jumpTo(nx)
                pill.x = nx
            }
        }
        onReleased: mouse => {
            if (seg._dragging) {
                seg._dragging = false
                // Snap to nearest segment centre; commit if changed.
                var centre = pill.x + pill.width / 2
                var best = seg._index
                var bestDist = 1e9
                for (var i = 0; i < seg.options.length; ++i) {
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
            } else {
                for (var j = 0; j < seg.options.length; ++j) {
                    var cj = segRepeater.itemAt(j)
                    if (cj && mouse.x >= 4 + cj.x
                            && mouse.x <= 4 + cj.x + cj.width) {
                        seg._select(j)
                        break
                    }
                }
            }
        }
        onCanceled: {
            seg._dragging = false
            seg._retargetPill(false)
        }
    }
    function _select(index) {
        if (index < 0 || index >= seg.options.length)
            return
        var v = seg.options[index].value
        if (v !== seg.value) {
            seg.value = v         // commits frame 1, pill tails
            seg.changed(v)
        }
        seg._retargetPill(false)
    }
    Keys.onLeftPressed: seg._select(Math.max(0, seg._index - 1))
    Keys.onRightPressed: seg._select(
        Math.min(seg.options.length - 1, seg._index + 1))
    function stepForTest(dtMs) {
        seg._pillX.stepForTest(dtMs)
        seg._pillW.stepForTest(dtMs)
    }

}
