import QtQuick
import GlassUI
import QtQuick.Shapes
import QtQuick.Window
// Integrated sidebar (Pratik Dec 20 + Dec 23 photo proof):
// ONE window, sidebar attached flush inside it -- no floating
// pane, no inset, no gap, full window height so the traffic
// lights live inside it (f-0232 Finder / f-1486 Settings).
// A sidebar that stops below the toolbar leaves the
// GlassWindow body cut-out clear above/below it: wallpaper
// strip + rounded slab corners (Disks photo Dec 23). Left
// corners follow the window radius, content edge is a
// hairline divider into the pure content surface.
// edge "right" mirrors it for inspector/history panes
// (Translate). squareTop/squareBottom for panes that sit
// under a full-width toolbar (Calculator history).
// SINGLE-PATH FILL (Pratik Dec 26 photos): the old build was a
// rounded Rectangle plus a full-height square-off Rectangle
// (width = windowRadius) painted OVER it in the same
// translucent colour. Translucent-over-translucent composites:
// alpha 0.84 over 0.84 = 0.974, so a 22px near-black strip ran
// down the sidebar's content edge in dark mode (and a milky
// strip in light). The material is now ONE antialiased Shape
// path -- rounded on the window edge, square on the content
// edge -- filled exactly once, so the frost is uniform edge
// to edge and the corner arc is AA-smooth instead of the
// aliased Rectangle stair Pratik photographed.
// batch1117 (Testing1114 F1-F10): right/top panes register a
// wallpaper cut-out like the left pane (Clear truly clear,
// hue carries, sheen/rim refraction edge), scroll-edge frost
// only while rows actually scroll under it at the Flickable's
// own edges and blocks veiled clicks, hidden/collapsed panes
// evict focus and disable their subtree, AT landmark, frost
// off under Reduce Transparency/Increase Contrast and never
// above the root alpha (no milky Clear band), edge validated
// + RTL mirroring, empty chrome drags/zooms the window and
// swallows right-click, divider continuous above caller
// content, empty/narrow guarded, inactive window dims and
// appearance flips cross-fade. "video me jesa hai wesa hi
// kro", "jo hai wahi kro unnecessary option build mat kro".
Item {
    id: root
    property string edge: "left" // left | right
    property bool squareTop: false
    property bool squareBottom: false
    // Scroll-edge frost: rows scrolling under the traffic
    // row / bottom edge fade into the sidebar material --
    // never a black shadow (material law). Enable where a
    // Flickable runs the full sidebar height.
    property bool scrollEdge: false
    property color color: Theme.sidebarGlass
    property int radius: Theme.windowRadius
    // Corner radii, clamped so a collapsing sidebar (width
    // animating to 0) never inverts the path.
    readonly property real _r: Math.max(0, Math.min(root.radius, root.width / 2, root.height / 2))
    readonly property real _rTL: root._right || root.squareTop ? 0 : root._r
    readonly property real _rTR: !root._right || root.squareTop ? 0 : root._r
    readonly property real _rBR: !root._right || root.squareBottom ? 0 : root._r
    readonly property real _rBL: root._right || root.squareBottom ? 0 : root._r
    Shape {
    // batch1052 F8: draggable divider (mac sidebar resize).
    // Only where the pane width IS Theme.sidebarWidth (the
    // toggle apps); fixed panes (Calculator tape, inspectors)
    // stay inert. Width clamps 160-340, persists per app.
    MouseArea {
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.right: root._right ? undefined : parent.right
        anchors.left: root._right ? parent.left : undefined
        anchors.rightMargin: root._right ? 0 : -3
        anchors.leftMargin: root._right ? -3 : 0
        width: 7; z: 5
        enabled: root.width > 1
                 && Math.abs(root.width - Theme.sidebarWidth) < 24
        cursorShape: Qt.SplitHCursor
        property real _startX: 0
        property int _startW: 0
        onPressed: mouse => {
            _startX = mapToItem(null, mouse.x, 0).x
            _startW = Theme.sidebarWidth }
        onPositionChanged: mouse => {
            if (!pressed) return
            var dx = mapToItem(null, mouse.x, 0).x - _startX
            Theme.sidebarWidth = Math.max(160, Math.min(340,
                _startW + (root._right ? -dx : dx))) }
        onReleased: Prefs.setSidebarWidthState(Theme.sidebarWidth)
        onDoubleClicked: {
            Theme.sidebarWidth = 216
            Prefs.setSidebarWidthState(216) }
    }
    Component.onCompleted: {
        var w = Prefs.sidebarWidthState()
        if (w > 0 && Math.abs(root.width - Theme.sidebarWidth) < 24)
            Theme.sidebarWidth = w
    }
        anchors.fill: parent
        antialiasing: true
        // antialiasing on the Shape (not a Rectangle) is what
        // smooths the 22px arc; rendererType is read-only on
        // Qt 6.4 and preferredRendererType is 6.6+, so the
        // default renderer stands on every Qt we ship.
        ShapePath {
            fillColor: root.color
            strokeColor: "transparent"
            strokeWidth: 0
            startX: root._rTL
            startY: 0
            PathLine {
                x: root.width - root._rTR
                y: 0
            }
            PathArc {
                x: root.width
                y: root._rTR
                radiusX: root._rTR
                radiusY: root._rTR
            }
            PathLine {
                x: root.width
                y: root.height - root._rBR
            }
            PathArc {
                x: root.width - root._rBR
                y: root.height
                radiusX: root._rBR
                radiusY: root._rBR
            }
            PathLine {
                x: root._rBL
                y: root.height
            }
            PathArc {
                x: 0
                y: root.height - root._rBL
                radiusX: root._rBL
                radiusY: root._rBL
            }
            PathLine {
                x: 0
                y: root._rTL
            }
            PathArc {
                x: root._rTL
                y: 0
                radiusX: root._rTL
                radiusY: root._rTL
            }
        }
    }
    // F6: edge is validated, case-insensitive; a typo warns
    // and falls back to left instead of silently mirroring
    // the divider to the wrong side.
    readonly property string _edgeNorm: root.edge.toLowerCase()
    readonly property bool _edgeValid:
        root._edgeNorm === "left" || root._edgeNorm === "right"
    onEdgeChanged: if (!root._edgeValid)
        console.warn("GlassSidebar: unknown edge", root.edge,
                     "- using left")
    readonly property bool _right: root._edgeNorm === "right"
    // F6: mac mirrors the sidebar under RTL; anchors of the
    // pane and its content flip, divider stays on the
    // content edge when the app layout mirrors the pane.
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    // F3: a hidden / collapsed / faded-out pane is inert --
    // subtree disabled (no Tab stop, no typing into an
    // invisible search field) and focus evicted below.
    // Callers that set enabled themselves own that binding.
    readonly property bool _usable: root.visible
        && root.opacity > 0.05 && root.width > 1 && root.height > 1
    enabled: root._usable
    activeFocusOnTab: false
    // F9: consistent mac sidebar width when the caller does
    // not size the pane; explicit width / anchors still win,
    // collapse-to-0 animations are untouched. Clip so narrow
    // panes crush-clip rows instead of spilling into content.
    implicitWidth: Theme.sidebarWidth
    clip: true
    // F10: Dark/Light/Clear-Tinted flips cross-fade the
    // material instead of snapping (instant under Reduce
    // Motion via Theme.fadeMs).
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    // F4: AT landmark -- rotor/landmark jump lands on the
    // sidebar, collapsed/empty state announced, never a
    // Tab stop, ignored while hidden.
    Accessible.role: Accessible.Grouping
    Accessible.name: root._right ? qsTr("Inspector") : qsTr("Sidebar")
    Accessible.description: !root._usable ? qsTr("Hidden")
        : !root._hasContent ? qsTr("Empty")
        : root._right ? qsTr("Right sidebar") : qsTr("Left sidebar")
    Accessible.ignored: !root._usable
    readonly property bool _winActive:
        Window.window ? Window.window.active : true
    property bool _hasContent: true
    property var _flick: null
    property real _flickTop: 0
    property real _flickBottom: root.height
    property bool _scrolledTop: false
    property bool _scrolledBottom: false
    readonly property bool _frostOn: root.scrollEdge
        && Theme.edgesOn && !Theme.solidGlass && root.width >= 44
    property string _registered: ""

    function _evictFocus() {
        var w = Window.window
        if (!w || !w.activeFocusItem) return
        var it = w.activeFocusItem
        while (it) {
            if (it === root) {
                w.contentItem.forceActiveFocus()
                return
            }
            it = it.parent
        }
    }
    on_UsableChanged: if (!root._usable) root._evictFocus()

    // F2: find the caller's scrolling surface (shallowest
    // Flickable/ListView descendant) so frost follows its
    // real scroll position and geometry, not the pane's.
    function _findFlick() {
        var queue = []
        for (var i = 0; i < root.children.length; i++)
            queue[queue.length] = root.children[i]
        for (var qi = 0; qi < queue.length; qi++) {
            var it = queue[qi]
            if (it.contentY !== undefined
                    && it.contentHeight !== undefined
                    && it.atYBeginning !== undefined
                    && it.atYEnd !== undefined)
                return it
            if (it.children)
                for (var j = 0; j < it.children.length; j++)
                    queue[queue.length] = it.children[j]
        }
        return null
    }
    function _syncFlick() {
        var f = root._flick
        if (!f) {
            root._scrolledTop = false
            root._scrolledBottom = false
            return
        }
        var p = f.mapToItem(root, 0, 0)
        root._flickTop = p.y
        root._flickBottom = p.y + f.height
        var scrollable = f.contentHeight > f.height + 1
        root._scrolledTop = scrollable && !f.atYBeginning
        root._scrolledBottom = scrollable && !f.atYEnd
    }
    function _scan() {
        root._flick = root._findFlick()
        var has = false
        for (var i = 0; i < root.children.length; i++) {
            var c = root.children[i]
            if (c._glassSidebarDecor) continue
            if (c.visible && c.width > 0 && c.height > 0) has = true
        }
        root._hasContent = has
        root._syncFlick()
    }
    Connections {
        target: root._flick
        function onContentYChanged() { root._syncFlick() }
        function onContentHeightChanged() { root._syncFlick() }
        function onHeightChanged() { root._syncFlick() }
        function onYChanged() { root._syncFlick() }
    }
    onChildrenChanged: root._scan()
    onHeightChanged: root._syncFlick()

    // F1: a pane flush to a window edge registers its width
    // with GlassWindow so the opaque body is cut out under
    // it and wallpaper hue carries the glass -- right
    // inspector (Translate) and squareTop history under a
    // toolbar (Calculator) included, not just the left
    // sidebar callers already bind sidebarPaneWidth for.
    function _registerPane() {
        var w = Window.window
        if (!w) return
        var pos = root.mapToItem(null, 0, 0)
        var physW = root.visible && root.width > 1
            ? Math.round(root.width) : 0
        if (pos.x + root.width >= w.width - 1
                && "sidebarRightPaneWidth" in w) {
            // Dec 30: never assign a no-op 0 -- in QML any
            // assignment destroys the caller's binding, so a
            // bound pane closing to 0 lost its cut-out binding
            // and reopened over the opaque body (slab).
            if (physW !== 0 || root._registered === "right")
                w.sidebarRightPaneWidth = physW
            if (physW !== 0) root._registered = "right"
        } else if (pos.x <= 1
                && "sidebarPaneWidth" in w
                && (w.sidebarPaneWidth === 0
                    || root._registered === "left")) {
            // Dec 27: ANY left-flush pane self-registers (Weather
            // never bound sidebarPaneWidth, so the opaque body
            // painted under its sidebar = flat slab, no blur).
            // Apps that bind sidebarPaneWidth keep their binding:
            // it is non-zero whenever their pane is open, so this
            // branch never fires for them.
            if (physW !== 0 || root._registered === "left")
                w.sidebarPaneWidth = physW
            if (physW !== 0) root._registered = "left"
        }
    }
    onWidthChanged: root._registerPane()
    onXChanged: root._registerPane()
    onVisibleChanged: root._registerPane()
    Component.onCompleted: { root._scan(); root._registerPane() }
    Component.onDestruction: {
        var w = Window.window
        if (!w) return
        if (root._registered === "right"
                && "sidebarRightPaneWidth" in w)
            w.sidebarRightPaneWidth = 0
        if (root._registered === "left"
                && "sidebarPaneWidth" in w)
            w.sidebarPaneWidth = 0
    }

    // F7: is the press on a real control/row (then it owns
    // the press) or on empty sidebar chrome (then the
    // window grammar owns it)? Flickables themselves are
    // not controls; their clipped-out delegates do not
    // count.
    function _hitInteractive(item, x, y, clip) {
        for (var i = 0; i < item.children.length; i++) {
            var c = item.children[i]
            if (!c.visible || !c.enabled || c.opacity <= 0.05)
                continue
            if (c === chromeArea) continue
            var p = c.mapToItem(root, 0, 0)
            var inside = x >= p.x && x < p.x + c.width
                && y >= p.y && y < p.y + c.height
            var childClip = clip
            if (c.contentY !== undefined
                    && c.contentHeight !== undefined)
                childClip = { x: p.x, y: p.y,
                              w: c.width, h: c.height }
            if (inside && (!clip
                    || (x >= clip.x && x < clip.x + clip.w
                        && y >= clip.y && y < clip.y + clip.h))
                    && c.contentY === undefined
                    && (c.activeFocusOnTab === true
                        || c.pressed !== undefined))
                return true
            if (c.children && root._hitInteractive(c, x, y, childClip))
                return true
        }
        return false
    }

    // Dec 27: NO sheen/shade gradient overlay -- mac sidebar
    // material is flat frost (f-0529/f-1491); the gradient +
    // black bottom shade stacked alpha over the one fill and
    // its all-corner radius notched the square content edge.
    // F10: inner glow ring + specular top rim + outer-edge
    // rim catch the light like the video glass edge; all
    // flatten under Reduce Transparency (tokens/edgesOn).
    Rectangle { property bool _glassSidebarDecor: true
                anchors.fill: parent; anchors.margins: 1
                radius: Math.max(0, root.radius - 1)
                color: "transparent"; z: 1
                visible: Theme.edgesOn && root.width >= 44
                border.width: 1; border.color: Theme.innerGlow }
    Rectangle { property bool _glassSidebarDecor: true
                anchors.top: parent.top; z: 1
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: root.radius
                anchors.rightMargin: root.radius
                height: 1; color: Theme.specular
                visible: Theme.edgesOn && root.width >= 44
                         && !root.squareTop }
    Rectangle { property bool _glassSidebarDecor: true
                anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.left: root._right ? undefined : parent.left
                anchors.right: root._right ? parent.right : undefined
                width: 1; color: Theme.rimSide; z: 1
                visible: Theme.edgesOn && root.width >= 44 }
    // F10: inactive window (or caller-disabled pane) dims
    // the sidebar ink/selection toward the content surface,
    // mac-style; never blocks input.
    Rectangle { property bool _glassSidebarDecor: true
                anchors.fill: parent; z: 1
                color: Theme.contentSurface
                opacity: root._winActive && root.enabled ? 0 : 0.22
                visible: opacity > 0.01
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs } } }
    // Scroll-edge frost strips (above scrolling rows z:0,
    // below traffic/header z:2 in the adopting apps).
    // F2: only while content is scrolled under that edge,
    // at the Flickable's own top/bottom, Theme height,
    // veiled rows cannot be clicked through the frost.
    // F5: gated off under solid glass; alpha caps at the
    // root alpha so Clear light gets no milky band.
    Rectangle { property bool _glassSidebarDecor: true
                z: 1; x: 0; width: parent.width
                y: root._flickTop
                height: Math.min(Theme.scrollEdgeHeight,
                                 root.height / 2)
                opacity: root._frostOn && root._scrolledTop ? 1 : 0
                visible: opacity > 0.01
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs } }
                gradient: Gradient {
                    GradientStop { position: 0
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, Math.min(0.3, root.color.a)) }
                    GradientStop { position: 1
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, 0) } }
                MouseArea { id: frostBlock; anchors.fill: parent
                    acceptedButtons: Qt.AllButtons
                    onPressed: function(mouse) { mouse.accepted = true }
                    onWheel: function(wheel) { wheel.accepted = true } } }
    Rectangle { property bool _glassSidebarDecor: true
                z: 1; x: 0; width: parent.width
                y: root._flickBottom - height
                height: Math.min(Theme.scrollEdgeHeight,
                                 root.height / 2)
                opacity: root._frostOn && root._scrolledBottom ? 1 : 0
                visible: opacity > 0.01
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs } }
                gradient: Gradient {
                    GradientStop { position: 0
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, 0) }
                    GradientStop { position: 1
                        color: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, Math.min(0.3, root.color.a)) } }
                MouseArea { anchors.fill: parent
                    acceptedButtons: Qt.AllButtons
                    onPressed: function(mouse) { mouse.accepted = true }
                    onWheel: function(wheel) { wheel.accepted = true } } }
    // Hairline divider on the content edge. F8: z:2 above
    // caller content and frost so the hairline is unbroken
    // end to end; DPR-snapped width so it does not shimmer
    // or vanish at fractional x during width animation.
    Rectangle { id: divider
                property bool _glassSidebarDecor: true
                anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.right: root._right ? undefined : parent.right
                anchors.left: root._right ? parent.left : undefined
                width: Math.max(1, Math.round(Screen.devicePixelRatio)
                                   / Screen.devicePixelRatio)
                color: Theme.separator; z: 2
                visible: root.width >= 44 }
    // F7: empty sidebar chrome is window chrome -- drag
    // moves the window, double-click zooms, right-click is
    // swallowed (no content menu from behind the pane).
    // Presses on real rows/controls propagate to them.
    MouseArea { id: chromeArea
        property bool _glassSidebarDecor: true
        // Let Qt dispatch to the actual control first, including TextInput,
        // pointer handlers and controls with keyboard navigation disabled.
        anchors.fill: parent; z: -1
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onWheel: function(wheel) { wheel.accepted = false }
        onPressed: function(mouse) {
            if (root._hitInteractive(root, mouse.x, mouse.y, null)) {
                mouse.accepted = false
                return
            }
            mouse.accepted = true
            var w = Window.window
            if (mouse.button === Qt.LeftButton && w
                    && w.visibility !== Window.FullScreen
                    && w.startSystemMove)
                w.startSystemMove()
        }
        onDoubleClicked: function(mouse) {
            if (root._hitInteractive(root, mouse.x, mouse.y, null)) {
                mouse.accepted = false
                return
            }
            mouse.accepted = true
            var w = Window.window
            if (w && w.toggleMaximised
                    && w.visibility !== Window.FullScreen)
                Qt.callLater(function() { w.toggleMaximised() })
        }
    }
}
