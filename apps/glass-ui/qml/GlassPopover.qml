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
// Click-away or Esc dismisses. CONTRACT (batch1072 F10): declare
// as a direct child of the window (contentItem) -- anchors.fill
// + local z mean a popover nested in a sidebar/container only
// catches clicks and clamps inside that parent and can be clipped
// or under higher-z siblings. Content goes in the default slot:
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
    // AT name (batch1072 F8); subclasses set a real title.
    property string accessibleName: "Popover"
    // Subclass gate (Share: never open an empty model, batch1062
    // hand-merge compatible).
    property bool canOpen: true
    property var _anchor: null
    property int _openGen: 0
    // Effective-height cap from the roomier side (F1); panel
    // content clips/scrolls inside instead of covering the anchor.
    property real _capH: 100000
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
    Accessible.role: Accessible.Dialog
    Accessible.name: root.accessibleName
    Accessible.ignored: !root._shown

    function openAt(anchor) {
        if (!anchor || !root.canOpen) return
        root._anchor = anchor
        root.anchorItem = anchor
        root.suppressFocusReturn = false
        const gen = ++root._openGen
        // Opened from Component.onCompleted, neither root nor anchor
        // is laid out yet (all zeros -> panel pinned top-left).
        if (root.width === 0 || anchor.width === 0) {
            // Retry next frame, bounded; the generation token lets
            // close()/a newer openAt cancel a queued retry so a
            // cancelled popover never resurrects (batch1072 F4).
            if (root._deferTries < 10) {
                root._deferTries++
                Qt.callLater(function() {
                    if (gen !== root._openGen || !anchor) return
                    root._openGen-- // _openAtNow re-checks via gen
                    root.openAt(anchor)
                })
            }
            return
        }
        root._deferTries = 0
        root._place(anchor)
        // One transient popover at a time (F5): registering closes
        // any previously shown instance first.
        Theme.registerPopover(root)
        root._shown = true
        root._focusFirst()
    }
    // Placement split out (batch1062-compatible) so panel-size /
    // window changes while open re-clamp instead of detaching (F6).
    function _place(anchor) {
        if (!anchor) return
        const p = anchor.mapToItem(root, 0, 0)
        const cx = p.x + anchor.width / 2
        const pw = root._panelW
        const roomBelow = root.height - 6 - (p.y + anchor.height + 10)
        const roomAbove = p.y - 10 - 6
        // Below if it fits, above if it fits, else the roomier
        // side with height capped to that room (F1) -- never paint
        // over the anchor with a window-tall panel.
        if (root._panelH <= roomBelow) root.arrowAbove = true
        else if (root._panelH <= roomAbove) root.arrowAbove = false
        else root.arrowAbove = roomBelow >= roomAbove
        const room = root.arrowAbove ? roomBelow : roomAbove
        root._capH = Math.max(0, room)
        const ph = Math.min(root._panelH, root._capH)
        panel.x = Math.max(6, Math.min(cx - pw / 2,
                                       root.width - pw - 6))
        panel.y = root.arrowAbove ? p.y + anchor.height + 10
                                  : Math.max(6, p.y - ph - 10)
        arrow.x = Math.max(panel.x + 14,
                           Math.min(cx - 8, panel.x + pw - 30))
        arrow.y = root.arrowAbove ? panel.y - 8 : panel.y + ph - 1
    }
    function _reposition() {
        if (root._shown && root._anchor && root.width > 0)
            root._place(root._anchor)
    }
    onWidthChanged: root._reposition()
    onHeightChanged: root._reposition()
    on_PanelWChanged: root._reposition()
    on_PanelHChanged: root._reposition()
    // First focusable content control becomes key on open (F7),
    // unless the caller already put focus inside the content.
    function _focusInside(item) {
        if (!root.Window) return false
        let it = root.Window.activeFocusItem
        while (it) { if (it === item) return true; it = it.parent }
        return false
    }
    function _firstFocusable(item) {
        for (let i = 0; i < item.children.length; i++) {
            const c = item.children[i]
            if (!c.visible || c.enabled === false) continue
            if (c.activeFocusOnTab) return c
            const deep = root._firstFocusable(c)
            if (deep) return deep
        }
        return null
    }
    function _focusFirst() {
        if (root._focusInside(contentHolder)) return
        const target = root._firstFocusable(contentHolder)
        if (target) target.forceActiveFocus()
        else root.forceActiveFocus()
    }
    function _reposition() {
        if (root._shown && root._anchor && root.width > 0)
            root._place(root._anchor)
    }
    onWidthChanged: root._reposition()
    onHeightChanged: root._reposition()
    onPanelWidthChanged: root._reposition()
    onPanelHeightChanged: root._reposition()
    function close() {
        root._openGen++ // cancel any deferred open (F4)
        Theme.unregisterPopover(root)
        if (root._shown) {
            root._shown = false; root.dismissed()
            // Focus returns to the anchor, never stranded
            // (1062 F2), unless a pick moved focus itself.
            if (!root.suppressFocusReturn && root.anchorItem
                    && root.anchorItem.visible
                    && root.anchorItem.enabled !== false)
                root.anchorItem.forceActiveFocus()
            else if (!root.suppressFocusReturn && root._anchor
                    && root._anchor.forceActiveFocus)
                root._anchor.forceActiveFocus()
        }
        root.suppressFocusReturn = false
    }
    Component.onCompleted: {
        const win = root.Window ? root.Window.window : null
        if (win && root.parent && root.parent !== win.contentItem)
            console.warn("GlassPopover: declare as a direct child "
                         + "of the window, not nested (batch1072 F10)")
    }
    Component.onDestruction: Theme.unregisterPopover(root)

    property int _deferTries: 0
    // Panel size cached: shadow + panel each re-ran the same
    // Math.min/max clamp on every window resize.
    readonly property real _panelW:
        Math.min(root.panelWidth, Math.max(160, root.width - 12))
    readonly property real _panelH:
        Math.min(root.panelHeight, Math.max(120, root.height - 12))
    focus: root._shown
    Keys.onEscapePressed: root.close()
    // Tab must not strand focus behind a shown popover with
    // Esc dead (batch1062 F2); subclasses with row grammar
    // (Share) handle Tab as movement in their own handler.
    Keys.onTabPressed: event => { event.accepted = true }
    Keys.onBacktabPressed: event => { event.accepted = true }
    // Click-away catcher exists only while shown (every popover
    // used to carry a full-window MouseArea from startup).
    // Active through the exit fade too: the second click of a
    // double-click dismisses/lands here, never on content
    // behind (batch1062 F5). All buttons claimed.
    Loader { anchors.fill: parent; active: root.visible
             sourceComponent: MouseArea {
                                          acceptedButtons: Qt.AllButtons
                                          hoverEnabled: true
                                          onPressed: mouse => {
                                              if (mouse.button !== Qt.LeftButton
                                                  && root._shown)
                                                  root.close() }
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
        height: Math.min(root._panelH, root._capH)
        radius: Theme.radiusPopover
        color: root.panelColor
        border.color: Theme.hairline; border.width: 1
        opacity: root._shown ? 1 : 0
        // Scale grows from the arrow nub when shown (F9), else
        // panel centre on the anchor edge.
        transform: Scale {
            id: panelScale
            origin.x: root.showArrow
                ? Math.max(0, Math.min(panel.width,
                                       arrow.x + 8 - panel.x))
                : panel.width / 2
            origin.y: root.arrowAbove ? 0 : panel.height
            xScale: root._shown || Theme.reduceMotion ? 1
                    : Theme.popoverScaleFrom
            yScale: xScale
            Behavior on xScale { enabled: !Theme.reduceMotion
                NumberAnimation {
                duration: root._shown ? Theme.popoverInMs
                                      : Theme.popoverOutMs
                easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : root._shown ? Theme.popoverInMs : Theme.popoverOutMs
            easing.type: Easing.OutCubic } }
        Item { id: contentHolder; anchors.fill: parent; anchors.margins: 14 }
        // Swallow under content (z:-1): empty-area presses of any
        // button + hover never reach behind (F2/F3); content rows
        // above still get their own right-click/hover.
        Loader { anchors.fill: parent; z: -1; active: root.visible
                 sourceComponent: MouseArea {
                     acceptedButtons: Qt.AllButtons
                     hoverEnabled: true
                     onClicked: {} } } // swallow, incl. fade-out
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
        // Nub is part of the panel: clicks on it swallow, never
        // dismiss via the catcher beneath (F9).
        MouseArea {
            id: arrowSwallow
            anchors.fill: parent
            enabled: root._shown
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onClicked: {}
        }
    }
}
