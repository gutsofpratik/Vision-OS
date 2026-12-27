import QtQuick
// Floating glass capsule grouping related toolbar controls.
// Video Finder f-0232 pills on pure white content; rim and
// hairline only, no capsule shadow (Pratik Dec 24).
//
// batch1197 (Testing batch1194 F1-F10): the pill owns its
// whole rect (pad, gaps, corners, disabled children swallow
// click/right/middle/double/drag/hover instead of leaking to
// content behind); fill routes through Theme.capsule in both
// modes (light black-alpha grey step, never white-on-white)
// over a GlassSlab, so Clear is truly clear with blur and
// refraction, Tinted firmer (dark charcoal, never white),
// solid under Reduce Transparency / Increase Contrast; an
// empty or all-hidden group collapses to 0x0 and takes no
// input; Accessible grouping with arrow/Home/End focus walk;
// vertical wheel swallowed, horizontal passes to a scroller
// behind; height follows the tallest visible child, pad
// clamped, spill clipped at the capsule (root stays
// unclipped: child tooltips must escape, GlassTooltip
// contract); hover/pressed wash, all-disabled pill dims;
// RTL mirrors exactly once; dead color/radius aliases and
// the dead specular strip removed (no caller set either,
// grep-verified; real refraction replaces the strip).
Item {
    id: root
    default property alias content: row.children
    property int pad: 2
    property bool wheelSwallow: true
    // AT group name; empty derives from child labels so
    // duplicate groups can be told apart when callers name
    // them. No visible option added ("jo hai wahi kro").
    property string accessibleName: ""
    // Own enabled flag (GetPill precedent): Item.enabled
    // false would disable the swallow overlay too and leak
    // input behind a disabled pill. Children that walk
    // ancestors (GlassIconButton, NavChevron) read this
    // false and go inert; the overlay below blocks the rest.
    property bool enabled: true
    readonly property int _pad: Math.max(0, Math.min(root.pad, 12))
    property bool _hasContent: false
    property bool _allDisabled: false
    property real _tallest: 0
    property real _contentW: 0
    property string _autoName: ""
    readonly property bool _rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
        || root.LayoutMirroring.enabled
    // Content width summed here, not row.implicitWidth:
    // positioner polish lags a child show/hide by a frame,
    // which left a pad-only sliver (runtime-verified).
    implicitWidth: root._hasContent
        ? root._contentW + root._pad * 2 : 0
    implicitHeight: root._hasContent
        ? Math.max(Theme.groupH, root._tallest + root._pad * 2) : 0

    function _isContent(c) {
        return c.visible && c.opacity > 0
            && (c.implicitWidth > 0 || c.implicitHeight > 0
                || c.width > 0 || c.height > 0)
    }
    function _refresh() {
        var kids = row.children, has = false, allDis = true
        var tallest = 0, names = [], contentW = 0, count = 0
        for (var i = 0; i < kids.length; i++) {
            var c = kids[i]
            if (!root._isContent(c)) continue
            has = true
            if (c.enabled) allDis = false
            tallest = Math.max(tallest,
                c.implicitHeight > 0 ? c.implicitHeight : c.height)
            contentW += c.width > 0 ? c.width : c.implicitWidth
            count++
            var n = ""
            try { n = c.label || c.Accessible.name || "" }
            catch (e) { n = "" }
            if (n && names.indexOf(n) < 0) names.push(n)
        }
        if (root._hasContent !== has) root._hasContent = has
        var ad = has && allDis
        if (root._allDisabled !== ad) root._allDisabled = ad
        if (root._tallest !== tallest) root._tallest = tallest
        if (count > 1) contentW += Theme.space2 * (count - 1)
        if (root._contentW !== contentW) root._contentW = contentW
        var auto = names.join(", ")
        if (auto.length > 80) auto = auto.substring(0, 80)
        if (root._autoName !== auto) root._autoName = auto
    }
    property var _watched: []
    function _rewire() {
        var i, c
        for (i = 0; i < root._watched.length; i++) {
            c = root._watched[i]
            try {
                c.visibleChanged.disconnect(root._refresh)
                c.enabledChanged.disconnect(root._refresh)
                c.opacityChanged.disconnect(root._refresh)
                c.implicitWidthChanged.disconnect(root._refresh)
                c.implicitHeightChanged.disconnect(root._refresh)
                c.widthChanged.disconnect(root._refresh)
                c.heightChanged.disconnect(root._refresh)
            } catch (e) {}
        }
        root._watched = []
        for (i = 0; i < row.children.length; i++) {
            c = row.children[i]
            c.visibleChanged.connect(root._refresh)
            c.enabledChanged.connect(root._refresh)
            c.opacityChanged.connect(root._refresh)
            c.implicitWidthChanged.connect(root._refresh)
            c.implicitHeightChanged.connect(root._refresh)
            c.widthChanged.connect(root._refresh)
            c.heightChanged.connect(root._refresh)
            root._watched.push(c)
        }
        root._refresh()
    }
    Component.onCompleted: root._rewire()
    Component.onDestruction: {
        for (var i = 0; i < root._watched.length; i++) {
            var c = root._watched[i]
            try {
                c.visibleChanged.disconnect(root._refresh)
                c.enabledChanged.disconnect(root._refresh)
                c.opacityChanged.disconnect(root._refresh)
                c.implicitWidthChanged.disconnect(root._refresh)
                c.implicitHeightChanged.disconnect(root._refresh)
                c.widthChanged.disconnect(root._refresh)
                c.heightChanged.disconnect(root._refresh)
            } catch (e) {}
        }
    }
    onEnabledChanged: {
        if (root.enabled) return
        // Focus must not strand inside a disabled pill.
        var f = root._focusedChild()
        if (f) {
            var t = root._focusTarget(f)
            if (t && t.activeFocus) t.focus = false
            else if (f.activeFocus) f.focus = false
        }
        root._refresh()
    }

    // Focus walk (F4): visible, enabled, opaque direct
    // children that can take focus themselves or contain a
    // focusable descendant. Clamp at the ends; Tab is the
    // entry/exit, exactly as before.
    function _focusTarget(c) {
        if (c.activeFocusOnTab) return c
        var kids = c.children || []
        for (var i = 0; i < kids.length; i++) {
            var k = kids[i]
            if (k.visible && k.enabled && k.activeFocusOnTab)
                return k
            var deep = root._focusTarget(k)
            if (deep) return deep
        }
        return null
    }
    function _candidates() {
        var out = [], kids = row.children
        for (var i = 0; i < kids.length; i++) {
            var c = kids[i]
            if (root._isContent(c) && c.enabled
                    && root._focusTarget(c))
                out.push(c)
        }
        return out
    }
    function _hasFocus(c) {
        if (c.activeFocus) return true
        var kids = c.children || []
        for (var i = 0; i < kids.length; i++)
            if (root._hasFocus(kids[i])) return true
        return false
    }
    function _focusedChild() {
        var kids = row.children
        for (var i = 0; i < kids.length; i++)
            if (root._hasFocus(kids[i])) return kids[i]
        return null
    }
    function _focusedItem(c) {
        if (c.activeFocus) return c
        var kids = c.children || []
        for (var i = 0; i < kids.length; i++) {
            var f = root._focusedItem(kids[i])
            if (f) return f
        }
        return null
    }
    // Children that own Left/Right themselves: sidebar
    // toggle collapse/expand, text cursor, segmented and
    // slider value steps. The group never steals those.
    function _ownsArrows(item) {
        if (!item) return false
        return item.horizontalArrowToggle === true
            || item.cursorPosition !== undefined
            || item.options !== undefined
            || (item.value !== undefined
                && item.detents !== undefined)
    }
    Keys.priority: Keys.BeforeItem
    Keys.onPressed: event => {
        if (!root.enabled || !root._hasContent) return
        if (event.modifiers & (Qt.ControlModifier
                | Qt.AltModifier | Qt.MetaModifier
                | Qt.ShiftModifier)) return
        var key = event.key
        if (key !== Qt.Key_Left && key !== Qt.Key_Right
                && key !== Qt.Key_Home && key !== Qt.Key_End)
            return
        var cur = root._focusedChild()
        if (!cur) return
        if (root._ownsArrows(root._focusedItem(cur))) return
        var cands = root._candidates()
        if (cands.length === 0) return
        var idx = cands.indexOf(cur)
        var next = idx
        if (key === Qt.Key_Home) next = 0
        else if (key === Qt.Key_End) next = cands.length - 1
        else {
            var forward = (key === Qt.Key_Right) !== root._rtl
            next = idx + (forward ? 1 : -1)
            next = Math.max(0, Math.min(cands.length - 1, next))
        }
        var target = root._focusTarget(cands[next])
        if (target) target.forceActiveFocus()
        event.accepted = true
    }

    Accessible.role: Accessible.Grouping
    Accessible.name: root.accessibleName.length > 0
        ? root.accessibleName : root._autoName
    Accessible.ignored: !root._hasContent
        || Accessible.name.length === 0

    // Capsule: slab (blur/refraction) under the themed fill
    // and hover wash, hairline rim, clipped to the pill so
    // slab fringe and spill never poke past the corner.
    Item {
        id: capsule
        anchors.fill: parent
        visible: root._hasContent
        clip: true
        GlassSlab {
            anchors.fill: parent
            anchors.margins: 1
            cornerR: height / 2
            baseColor: Theme.dark ? "#3a3a3c" : "#f2f2f5"
        }
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: (root._allDisabled || !root.enabled)
                ? Theme.disabledCapsule : Theme.capsule
            border.color: Theme.hairline
            border.width: Theme.hairlineWidth
            Behavior on color {
                ColorAnimation { duration: Theme.hoverMs } }
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: Theme.hairlineWidth
            radius: height / 2
            color: !root.enabled || root._allDisabled
                ? "transparent"
                : (swallow.pressed && swallow.containsMouse)
                  ? Theme.hover
                  : swallow.containsMouse
                    ? Theme.capsuleHover : "transparent"
            Behavior on color {
                ColorAnimation { duration: Theme.hoverMs } }
        }
    }
    // Dead-zone swallow under the Row: real children above
    // receive input first; pad, gaps, corners and disabled
    // children land here and stop. Vertical wheel stops,
    // horizontal passes to a scroller behind. An opacity-0
    // or empty pill takes nothing.
    MouseArea {
        id: swallow
        anchors.fill: parent
        visible: root._hasContent
        enabled: root.enabled && root.opacity > 0.01
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        preventStealing: true
        propagateComposedEvents: false
        cursorShape: Qt.ArrowCursor
        onClicked: mouse => mouse.accepted = true
        onDoubleClicked: mouse => mouse.accepted = true
        onWheel: wheel => {
            if (Math.abs(wheel.angleDelta.x)
                    > Math.abs(wheel.angleDelta.y))
                wheel.accepted = false
            else
                wheel.accepted = true
        }
    }
    // Spill clipper: clips only when an explicit root size
    // is smaller than the content (narrow window), so
    // tooltips escape in the normal case. The Row keeps its
    // natural size: constraining a positioner hides the
    // children that do not fit (visible=false), which would
    // deadlock the empty-group gate at startup.
    Item {
        anchors.fill: parent
        clip: root.width < root._contentW + root._pad * 2
            || root.height < row.implicitHeight
        Row {
            id: row
            spacing: Theme.space2
            // Mirror exactly once: inherited LayoutMirroring
            // already flips positioner children, so only set
            // layoutDirection when mirroring has not done it.
            layoutDirection: (root._rtl
                    && !row.LayoutMirroring.enabled)
                ? Qt.RightToLeft : Qt.LeftToRight
            x: (root.width - width) / 2
            y: (root.height - height) / 2
            onChildrenChanged: root._rewire()
        }
    }
    // Wheel over capsule chrome never scrolls content below
    // (batch1172 F11; NavButtons opts out, its handler owns).
    MouseArea { anchors.fill: parent; z: -1
                enabled: root.wheelSwallow && root._hasContent
                acceptedButtons: Qt.NoButton
                onWheel: wheel => wheel.accepted = true }
    // Disabled pill still owns its rect: overlay above the
    // Row swallows everything, fires nothing.
    MouseArea {
        anchors.fill: parent
        visible: root._hasContent
        enabled: !root.enabled && root.opacity > 0.01
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        preventStealing: true
        propagateComposedEvents: false
        cursorShape: Qt.ArrowCursor
        onClicked: mouse => mouse.accepted = true
        onDoubleClicked: mouse => mouse.accepted = true
        onWheel: wheel => {
            if (Math.abs(wheel.angleDelta.x)
                    > Math.abs(wheel.angleDelta.y))
                wheel.accepted = false
            else
                wheel.accepted = true
        }
    }
}
