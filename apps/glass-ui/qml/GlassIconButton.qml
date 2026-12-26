import QtQuick
// Icon-first toolbar button: drawn glyph, hover fill (80 ms), press
// scale 0.98 (0 under Reduce Motion), instant focus ring, keyboard
// Space/Return. Geometry on grid: 34x28 r14, glyph 17.
// Press grammar (batch357, testing354 F3-F8): highlight on
// key-down, fire once on key-up, auto-repeat never, Esc cancels
// a held key / otherwise releases toolbar focus, arrows walk
// the focus chain (mac Full Keyboard Access). A hidden or
// disabled ancestor makes the button inert: no focus, no
// activation, no AT focus. Dragging off a held press
// un-highlights; the help tag dismisses on activation and
// returns only on re-hover. The glyph never overflows its box.
Rectangle {
    id: root
    property string icon: "search"
    property string label: ""
    property bool selected: false
    // Glyph box override (small hit areas, e.g. Calendar
    // mini-month 24x22 wants a 13 glyph, not 17).
    property int glyphSize: Theme.iconGlyph
    // Tooltip API consumer apps already set (round1): text
    // defaults to the label, "" disables; toolTipAbove for
    // bottom-bar buttons. GlassTooltip auto-places; the flag is
    // honoured as the preferred side via anchors below.
    property string toolTip: root.label
    property bool toolTipAbove: false
    // batch1052 opt-ins (sidebar toggle): glyph weight override,
    // flipped tooltip stays up, mouse click leaves keyboard
    // focus in content, Esc moves on instead of nowhere,
    // Left/Right mean collapse/expand, secondary buttons and
    // wheel are swallowed instead of falling through.
    property string glyphWeight: ""
    property bool tipReshowOnActivate: false
    property bool mouseStealsFocus: true
    property bool escapeFocusNext: false
    property bool horizontalArrowToggle: false
    property bool swallowSecondary: false
    property string toolTipSuffix: ""
    signal horizontalArrow(bool expand)
    // batch642 (testing639): destination/disabled reason for AT,
    // focus never dropped when this button disables/hides (F2:
    // move to focusFallback, else next/prev in chain), opt-out
    // of keyboard focus (Presentation presenting, F3), wheel
    // swallowed over toolbar chrome (F11), long-press/right/
    // mouse side buttons for history navigation (F1/F4).
    property string accessibleDescription: ""
    property var focusFallback: null
    property bool keyboardFocusable: true
    property bool swallowWheel: false
    signal longPressed()
    signal rightClicked()
    signal extraBack()
    signal extraForward()
    // enabled is Item.enabled: ancestor disable propagates.
    // visible does NOT propagate to children, so liveness walks
    // the ancestor chain (batch357 F3).
    signal clicked()
    property bool _live: true
    property bool _ready: false
    property var _liveWatched: []
    property int _heldKey: 0
    property bool _tipSuppressed: false
    readonly property bool _keyHeld: root._heldKey !== 0
    readonly property bool _pressedVisual: root._live
        && ((area.pressed && area.containsMouse) || root._keyHeld)
    readonly property bool _focused: root.activeFocus && root._live
                                     && Theme.keyboardNavigation
    readonly property int _glyph: Math.max(0, Math.min(root.glyphSize,
                                                       root.width,
                                                       root.height))
    function _computeLive() {
        var it = root
        while (it) {
            if (!it.visible || !it.enabled) return false
            it = it.parent
        }
        return true
    }
    function _refreshLive() { root._live = root._computeLive() }
    function _rewireLive() {
        for (var n = 0; n < root._liveWatched.length; n++) {
            root._liveWatched[n].visibleChanged
                .disconnect(root._refreshLive)
            root._liveWatched[n].enabledChanged
                .disconnect(root._refreshLive)
        }
        root._liveWatched = []
        var it = root
        while (it) {
            it.visibleChanged.connect(root._refreshLive)
            it.enabledChanged.connect(root._refreshLive)
            root._liveWatched.push(it)
            it = it.parent
        }
        root._refreshLive()
    }
    function _activate() {
        if (!root._live) return
        // mac help tag dismisses on click; it must not flip its
        // text under a stationary cursor (batch357 F6).
        if (area.containsMouse && !root.tipReshowOnActivate)
            root._tipSuppressed = true
        else if (root.tipReshowOnActivate)
            root._tipSuppressed = false
        root.clicked()
    }
    function _moveFocus(dir) {
        var n = root.nextItemInFocusChain(dir > 0)
        var guard = 0
        while (n && n !== root && guard++ < 100) {
            if (n.activeFocusOnTab && n.visible && n.enabled
                    && n.width > 0 && n.height > 0) {
                n.forceActiveFocus()
                return true
            }
            n = n.nextItemInFocusChain(dir > 0)
        }
        return false
    }
    on_LiveChanged: {
        if (root._ready && !root._live) {
            root._heldKey = 0
            if (root.activeFocus) {
                var fb = root.focusFallback
                if (fb && fb.visible && fb.enabled)
                    fb.forceActiveFocus()
                else if (!root._moveFocus(1) && !root._moveFocus(-1))
                    root.focus = false
            }
        }
    }
    onParentChanged: if (root._ready) root._rewireLive()
    Component.onCompleted: {
        root._rewireLive(); root._ready = true
        if (!root._live && root.activeFocus) root.focus = false
    }
    Component.onDestruction: {
        for (var n = 0; n < root._liveWatched.length; n++) {
            root._liveWatched[n].visibleChanged
                .disconnect(root._refreshLive)
            root._liveWatched[n].enabledChanged
                .disconnect(root._refreshLive)
        }
    }
    implicitWidth: Theme.iconButtonW; implicitHeight: Theme.iconButtonH
    radius: Theme.radiusCard
    // Disabled: glyph drops to Theme.disabledText, selection fill to
    // the grey capsule — no blanket opacity (0.35 put the glyph at
    // ~3.2:1 dark / ~2.2:1 light against the body).
    scale: root._pressedVisual && !Theme.reduceMotion
           ? Theme.pressScaleIcon : 1
    // Selected = neutral lighter pill + ink glyph, NEVER accent
    // blue (mac toolbar grammar, same rule as GlassSegmented;
    // accent fill read as a blue slab in Files view pill).
    // Selected disc must read on the white capsule in LIGHT mode:
    // segmentedPill is white there (white-on-white, invisible --
    // video f-0242 selected list disc is pale GREY). Grey step in
    // light, lighter-grey step in dark, never accent.
    color: !root.enabled ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root.selected ? (Theme.dark ? Theme.segmentedPill
                                       : Theme.sidebarSelection)
         : root._pressedVisual ? Theme.sidebarSelectionHover
         : (area.containsMouse && root._live ? Theme.hover : "transparent")
    border.color: root._focused ? Theme.focusRing : "transparent"
    border.width: root._focused ? 2 : 0
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root._live && root.keyboardFocusable
    onActiveFocusChanged: {
        if (root.activeFocus) Theme.noteFocusArrival()
        else root._heldKey = 0
    }
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!root._live) return
        if (event.key === Qt.Key_Escape) {
            // Held key: cancel it. Otherwise Esc leaves the
            // toolbar (focus back to content, batch357 F7).
            if (root._keyHeld) root._heldKey = 0
            else if (root.escapeFocusNext) {
                root._moveFocus(1)
                if (root.activeFocus) root.focus = false
            } else root.focus = false
            event.accepted = true
        } else if (event.key === Qt.Key_Home
                   || event.key === Qt.Key_End) {
            var dir = event.key === Qt.Key_Home ? -1 : 1
            var n = root, last = root, guard2 = 0
            while (guard2++ < 200) {
                var nx = n.nextItemInFocusChain(dir > 0)
                if (!nx || nx === root) break
                n = nx
                if (n.activeFocusOnTab && n.visible && n.enabled
                        && n.width > 0 && n.height > 0) last = n
            }
            if (last !== root) last.forceActiveFocus()
            event.accepted = true
        } else if (event.key === Qt.Key_Right
                   || event.key === Qt.Key_Left) {
            // batch1052: Left/Right mean collapse/expand for
            // the sidebar toggle; otherwise focus move, RTL
            // via LayoutMirroring (pile fix, not app direction).
            var rtl = LayoutMirroring.enabled
            if (root.horizontalArrowToggle)
                root.horizontalArrow((event.key === Qt.Key_Right)
                                     !== rtl)
            else root._moveFocus((event.key === Qt.Key_Right)
                                 !== rtl ? 1 : -1)
            event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            root._moveFocus(1); event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            root._moveFocus(-1); event.accepted = true
        } else if (event.key === Qt.Key_Space
                   || event.key === Qt.Key_Return
                   || event.key === Qt.Key_Enter) {
            // Arm on down, fire on up; auto-repeat (and synthetic
            // repeats while held) never re-arms or re-fires.
            if (!event.isAutoRepeat && root._heldKey === 0)
                root._heldKey = event.key
            event.accepted = true
        }
    }
    Keys.onReleased: event => {
        if (event.key === root._heldKey && root._heldKey !== 0) {
            root._heldKey = 0
            if (!event.isAutoRepeat) root._activate()
            event.accepted = true
        }
    }
    GlassIcon { anchors.centerIn: parent; name: root.icon
                weight: root.glyphWeight.length > 0 ? root.glyphWeight
                : root.selected ? "fill" : "bold"
                width: root._glyph; height: root._glyph
                color: !root.enabled ? Theme.disabledGlyph
                 : root.selected ? Theme.text
                 : Qt.rgba(Theme.text.r, Theme.text.g,
                           Theme.text.b, 0.72) }
    MouseArea { id: area; anchors.fill: parent
                preventStealing: true
                hoverEnabled: root._live // no hover while inert
                enabled: root._live
                acceptedButtons: root.swallowSecondary
                    ? Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                      | Qt.BackButton | Qt.ForwardButton
                    : Qt.LeftButton | Qt.RightButton
                      | Qt.BackButton | Qt.ForwardButton
                pressAndHoldInterval: 450
                cursorShape: Qt.ArrowCursor
                onExited: root._tipSuppressed = false
                onWheel: wheel => { if (root.swallowWheel
                                        || root.swallowSecondary)
                                        wheel.accepted = true }
                onPressAndHold: root.longPressed()
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton) {
                        root.rightClicked(); return }
                    if (mouse.button === Qt.BackButton) {
                        root.extraBack(); return }
                    if (mouse.button === Qt.ForwardButton) {
                        root.extraForward(); return }
                    if (mouse.button !== Qt.LeftButton) return
                    Theme.noteMouseFocus()
                    if (root.mouseStealsFocus
                            && root.keyboardFocusable
                            && !root.activeFocus)
                        root.forceActiveFocus()
                    root._activate() } }
    // Icon-only controls name themselves on hover (label was
    // Accessible-only before: 130 toolbar buttons, no tooltip).
    GlassTooltip { text: root.toolTip.length > 0
                         ? root.toolTip + root.toolTipSuffix : ""
                   shown: area.containsMouse && root._live
                          && !root._tipSuppressed
                          && root.toolTip.length > 0
                   above: root.toolTipAbove }
    Accessible.role: Accessible.Button
    Accessible.name: root.label.length > 0 ? root.label : root.toolTip
    Accessible.description: root.accessibleDescription
    Accessible.focusable: root._live && root.keyboardFocusable
    Accessible.onPressAction: root._activate()
}
