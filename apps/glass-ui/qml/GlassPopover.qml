// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the click-away and
// swallow MouseAreas (panel painted, outside click dead)
// silently never existed. Unbound, Loader captures of root.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQuick.Window
// Glass popover: anchored frosted panel (menuGlass), hairline,
// no shadow, fade+scale from the anchor edge. No arrow by
// default -- video popovers (Weather 12:03, Calendar 09:13) float
// arrowless by their anchor; showArrow:true for the Share grammar
// (round1 7:48: nub pointing at the toolbar share glyph).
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
    property bool showArrow: false
    readonly property color panelColor: Theme.menuGlass
    readonly property bool shown: _shown
    property bool _shown: false
    signal dismissed()
    // Anchor that opened us: Esc/click-away returns focus to it
    // (mac popup grammar); a pick that moves focus itself sets
    // suppressFocusReturn before close().
    property var anchorItem: null
    property bool suppressFocusReturn: false
    // Optional: function(x, y) -> bool, called on click-away in
    // popover coordinates; return true when the click was
    // forwarded to another control instead of being eaten.
    property var clickAwayHandler: null
    visible: root._shown || panel.opacity > 0.01
    anchors.fill: parent
    z: 19000

    function openAt(anchor) {
        // Opened from Component.onCompleted, neither root nor anchor
        // is laid out yet (all zeros -> panel pinned top-left).
        if (root.width === 0 || anchor.width === 0) {
            // No Timer object per popover for this rare path: retry
            // next frame, bounded so a never-laid-out anchor cannot
            // spin callLater forever.
            if (root._deferTries < 10) {
                root._deferTries++
                Qt.callLater(function() { root.openAt(anchor) })
            }
            return
        }
        root._deferTries = 0
        const p = anchor.mapToItem(root, 0, 0)
        const cx = p.x + anchor.width / 2
        const pw = panel.width, ph = panel.height
        root.arrowAbove = (p.y + anchor.height + ph + 16 <= root.height)
        panel.x = Math.max(6, Math.min(cx - pw / 2,
                                       root.width - pw - 6))
        panel.y = root.arrowAbove ? p.y + anchor.height + 10
                                  : Math.max(6, p.y - ph - 10)
        arrow.x = Math.max(panel.x + 14,
                           Math.min(cx - 8, panel.x + pw - 30))
        arrow.y = root.arrowAbove ? panel.y - 8 : panel.y + ph - 1
        root.anchorItem = anchor
        root.suppressFocusReturn = false
        root._shown = true
        root.forceActiveFocus()
    }
    function close() {
        if (!root._shown) return
        root._shown = false; root.dismissed()
        if (!root.suppressFocusReturn && root.anchorItem
                && root.anchorItem.visible
                && root.anchorItem.enabled !== false)
            root.anchorItem.forceActiveFocus()
        root.suppressFocusReturn = false
    }
    // Resize detaches the panel from its anchor: dismiss
    // instead of floating at stale coordinates.
    onWidthChanged: if (root._shown) root.close()
    onHeightChanged: if (root._shown) root.close()

    property int _deferTries: 0
    // Panel size cached: shadow + panel each re-ran the same
    // Math.min/max clamp on every window resize.
    readonly property real _panelW:
        Math.min(root.panelWidth, Math.max(160, root.width - 12))
    readonly property real _panelH:
        Math.min(root.panelHeight, Math.max(120, root.height - 12))
    focus: root._shown
    Keys.onEscapePressed: root.close()
    // Click-away catcher exists only while shown (every popover
    // used to carry a full-window MouseArea from startup).
    Loader { anchors.fill: parent; active: root._shown
             sourceComponent: MouseArea {
                                          onClicked: function(mouse) {
                                              if (root.clickAwayHandler)
                                                  root.clickAwayHandler(
                                                      mouse.x, mouse.y)
                                              root.close() }
                                          // Wheel scrolls the page
                                          // under a stale panel:
                                          // dismiss instead.
                                          onWheel: function(wheel) {
                                              wheel.accepted = true
                                              root.close() } } }

    // No popover shadow (Pratik Dec 24): hairline only.
    Rectangle {
        id: panel
        width: root._panelW
        height: root._panelH
        radius: Theme.radiusPopover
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
        Item { id: contentHolder; anchors.fill: parent; anchors.margins: 14 }
        Loader { anchors.fill: parent; z: -1; active: root._shown
                 sourceComponent: MouseArea {
                                              onClicked: {} } } // swallow
    }
    // Arrow nub (round1 7:48 Share popover): a clean triangle
    // merged into the panel edge, hairline on the two exposed
    // sides only -- the old rotated square let the panel border
    // line cross the nub. Base overlaps the panel edge by 1px
    // so the fill seams invisibly; drawn above the panel.
    Canvas {
        id: arrow
        width: 16; height: 9
        visible: root.visible && root.showArrow
        opacity: panel.opacity
        // Repaint when material/appearance flips under it.
        readonly property color _fill: root.panelColor
        readonly property color _edge: Theme.hairline
        readonly property bool _above: root.arrowAbove
        on_FillChanged: requestPaint()
        on_EdgeChanged: requestPaint()
        on_AboveChanged: requestPaint()
        onPaint: {
            const ctx = arrow.getContext("2d")
            ctx.reset()
            const w = arrow.width, h = arrow.height
            // arrowAbove: panel below anchor, nub points UP.
            const tipY = root.arrowAbove ? 0.5 : h - 0.5
            const baseY = root.arrowAbove ? h : 0
            ctx.beginPath()
            ctx.moveTo(0, baseY)
            ctx.lineTo(w / 2, tipY)
            ctx.lineTo(w, baseY)
            ctx.closePath()
            ctx.fillStyle = root.panelColor
            ctx.fill()
            ctx.beginPath()
            ctx.moveTo(0, baseY)
            ctx.lineTo(w / 2, tipY)
            ctx.lineTo(w, baseY)
            ctx.strokeStyle = Theme.hairline
            ctx.lineWidth = 1
            ctx.stroke()
        }
    }
}
