pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// Glass popover: anchored translucent panel with a small arrow pointing
// at its anchor, hairline, soft shadow, fade+scale from the anchor edge.
// Click-away or Esc dismisses. Content goes in the default slot:
//   GlassPopover { id: pop; panelWidth: 280; panelHeight: 180; Column { ... } }
//   pop.openAt(anchorItem)  // centres under the anchor, flips above
//                           // when there is no room below, clamps in-window
// Motion: `shown` drives fade+scale (fadeMs OutCubic); `visible`
// outlives the exit fade so closing animates, interruptible both ways.
// Original component, no Apple/Microsoft assets.
Item {
    id: root
    default property alias content: contentHolder.data
    property int panelWidth: 300
    property int panelHeight: 200
    property bool arrowAbove: true // arrow on top edge (panel below anchor)
    readonly property color panelColor: Theme.panelColor
    readonly property bool shown: _shown
    property bool _shown: false
    signal dismissed()
    // Shared alive gate: root/shadow/arrow each re-ran it per frame.
    readonly property bool _alive: root._shown || panel.opacity > 0.01
    visible: root._alive
    anchors.fill: parent
    z: 19000

    function openAt(anchor) {
        if (!anchor)
            return
        // Opened from Component.onCompleted, neither root nor anchor
        // is laid out yet (all zeros -> panel pinned top-left).
        if (!(root.width > 0) || !(anchor.width > 0)
                || !isFinite(anchor.height)) {
            // No Timer object per popover for this rare path: retry
            // next frame, bounded so a never-laid-out anchor cannot
            // spin callLater forever.
            if (root._deferTries < 10) {
                root._deferTries++
                root._deferAnchor = anchor
                Qt.callLater(root._retryOpen) // named, no closure
            }
            return
        }
        root._deferTries = 0
        const p = anchor.mapToItem(root, 0, 0)
        // Anchor in another window / destroyed mid-defer maps to
        // NaN and parked the panel at x:NaN, invisible but shown.
        if (!isFinite(p.x) || !isFinite(p.y))
            return
        const cx = p.x + anchor.width / 2
        const pw = panel.width, ph = panel.height
        root.arrowAbove = (p.y + anchor.height + ph + 16 <= root.height)
        panel.x = Math.max(6, Math.min(cx - pw / 2,
                                       root.width - pw - 6))
        panel.y = root.arrowAbove ? p.y + anchor.height + 10
                                  : Math.max(6, p.y - ph - 10)
        // Clamp inside the panel even when it is narrower than
        // the arrow margins (inverted max/min pushed it out).
        arrow.x = Math.max(panel.x + 4,
                           Math.min(cx - 7,
                                    Math.max(panel.x + 4,
                                             panel.x + pw - 18)))
        arrow.y = root.arrowAbove ? panel.y - 6 : panel.y + ph - 8
        if (!root._shown)
            root._returnFocus = anchor
        root._shown = true
        Theme.keyboardFocus = false // focus-visible: no ring on open
        // Focus first focusable content (a field/button in
        // the popover), not the inert root: typing went
        // nowhere until the user clicked inside.
        const first = root._firstFocusable(contentHolder)
        if (first) first.forceActiveFocus()
        else root.forceActiveFocus()
    }
    property var _returnFocus: null
    function _firstFocusable(item) {
        if (!item || !item.visible || item.opacity <= 0)
            return null
        if (item !== contentHolder && item.activeFocusOnTab
                && item.enabled !== false
                && item.width > 0 && item.height > 0)
            return item
        const kids = item.children
        for (let i = 0; i < kids.length; ++i) {
            const hit = root._firstFocusable(kids[i])
            if (hit) return hit
        }
        return null
    }
    function close() {
        // Cancel a pending deferred open too: close() during the
        // layout retry used to be undone a frame later.
        root._deferAnchor = null
        root._deferTries = 0
        if (root._shown) {
            root._shown = false; root.dismissed()
            // Return focus to the anchor (Dialog/Sheet
            // grammar); closing stranded it on the root.
            const t = root._returnFocus; root._returnFocus = null
            if (t && t.visible && t.enabled !== false)
                t.forceActiveFocus()
        }
    }

    property int _deferTries: 0
    property var _deferAnchor: null
    function _retryOpen() {
        if (root._deferAnchor) root.openAt(root._deferAnchor)
    }
    // Panel size cached: shadow + panel each re-ran the same
    // Math.min/max clamp on every window resize.
    // Finite panel size: panelWidth:NaN made every clamp NaN
    // and the panel vanished while shown.
    readonly property real _wantW: isFinite(root.panelWidth)
        ? Math.max(0, root.panelWidth) : 300
    readonly property real _wantH: isFinite(root.panelHeight)
        ? Math.max(0, root.panelHeight) : 200
    readonly property real _panelW: Math.max(0,
        Math.min(root._wantW, Math.max(160, root.width - 12),
                 Math.max(0, root.width - 12)))
    readonly property real _panelH: Math.max(0,
        Math.min(root._wantH, Math.max(120, root.height - 12),
                 Math.max(0, root.height - 12)))
    focus: root._shown
    Keys.onEscapePressed: if (root._shown) root.close()
    // Window resized under a shown popover: panel x/y were
    // imperative at open and could sit off-window with the
    // arrow pointing at nothing. Re-clamp both.
    function _reclamp() {
        if (!root._shown)
            return
        panel.x = Math.max(6, Math.min(panel.x,
                                       root.width - panel.width - 6))
        panel.y = Math.max(6, Math.min(panel.y,
                                       root.height - panel.height - 6))
        arrow.x = Math.max(panel.x + 4,
                           Math.min(arrow.x,
                                    Math.max(panel.x + 4,
                                             panel.x + panel.width - 18)))
        arrow.y = root.arrowAbove ? panel.y - 6
                                  : panel.y + panel.height - 8
    }
    onWidthChanged: root._reclamp()
    onHeightChanged: root._reclamp()
    // Click-away catcher exists only while shown (every popover
    // used to carry a full-window MouseArea from startup).
    Loader { width: parent.width; height: parent.height
             active: root._shown
             sourceComponent: MouseArea { width: parent.width
                                          height: parent.height
                                          onClicked: root.close() } }

    Rectangle { // shadow (direct rect; Loader was a second object)
        visible: root._alive
        x: panel.x; y: panel.y + Theme.shadowAnchoredY
        width: panel.width
        height: panel.height; radius: Theme.radiusPopover
        color: Theme.shadowSoft; opacity: panel.opacity }
    Rectangle {
        id: panel
        width: root._panelW
        height: root._panelH
        radius: Theme.radiusPopover
        // Caller content taller/wider than the panel spilled
        // past the rounded corners (Sheet/Dialog clip).
        clip: true
        color: root.panelColor
        border.color: Theme.hairline; border.width: 1
        opacity: root._shown ? 1 : 0
        scale: root._shown || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
        transformOrigin: root.arrowAbove ? Item.Top : Item.Bottom
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : root._shown ? Theme.popoverInMs : Theme.popoverOutMs
            easing.type: Easing.OutCubic } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation {
            duration: root._shown ? Theme.popoverInMs : Theme.popoverOutMs
            easing.type: Easing.OutCubic } }
        Item { id: contentHolder; x: 14; y: 14
               width: Math.max(0, parent.width - 28)
               height: Math.max(0, parent.height - 28) }
        Loader { width: parent.width; height: parent.height
                 z: -1; active: root._shown
                 sourceComponent: MouseArea { width: parent.width
                                              height: parent.height
                                              onClicked: {} } } // swallow
    }
    // Arrow: rotated square sharing the panel material; the half inside
    // the panel is hidden by drawing order (panel border line crosses it,
    // which reads as the hairline continuing around the arrow).
    Rectangle { // arrow (direct rect, same reason as shadow)
        id: arrow
        width: 14; height: 14
        visible: root._alive
        rotation: 45; radius: 2
        color: root.panelColor
        border.color: Theme.hairline; border.width: 1
        opacity: panel.opacity
        z: -1
    }
}
