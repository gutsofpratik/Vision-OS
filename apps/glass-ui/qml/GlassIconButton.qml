import QtQuick
import QtQuick.Layouts
// Icon-first toolbar button: drawn glyph, hover fill (80 ms), press
// scale 0.98 (0 under Reduce Motion), instant focus ring, keyboard
// Space/Return. Geometry on grid: 34x28 true pill, glyph 17.
// Press grammar (batch357, testing354 F3-F8): highlight on
// key-down, fire once on key-up, auto-repeat never, Esc cancels
// a held key / otherwise releases toolbar focus, arrows walk
// the toolbar group (mac Full Keyboard Access). A hidden or
// disabled ancestor makes the button inert: no focus, no
// activation, no AT focus. Dragging off a held press
// un-highlights; the help tag dismisses on activation and
// returns only on re-hover. The glyph never overflows its box.
// batch1177 (Testing batch1174 F1-F10): a faded-out button is
// inert to mouse/AT-press (opacity self+ancestors), Tab arrival
// still reveals a self-faded hover-reveal button (Clock remove);
// right/back/forward fall through unless swallowSecondary opts
// in, middle is owned inertly; long-press is opt-in
// (longPressEnabled) and suppresses its release click; selected
// is AT checkable/checked and pressed fill wins over selected;
// held keys are a set (one fire per gesture, mouse/AT clears);
// arrows/Home/End/type-ahead stay inside the toolbar row/column
// and skip hidden-ancestor items; a disabled-but-visible button
// still shows its name+reason help tag and is AT-focusable,
// while keyboardFocusable:false also blocks AT press; naming is
// trimmed with an icon fallback, suffix spacing normalised;
// true-pill radius, focus ring on Theme tokens outside the
// fill, squeezed-to-nothing leaves the Tab chain; hover fill is
// the glassAlpha capsule token (Clear truly clear in both
// modes, safed milky only light+Tinted via the token, Tinted
// dark charcoal step -- sampled blur/refraction stays
// compositor work, never faked in-scene).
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
    // batch1177: long-press only where a consumer exists --
    // without the opt-in a slow press is a normal click, and
    // right/back/forward only where swallowSecondary opts in,
    // otherwise they fall through to content/context menus.
    property bool longPressEnabled: false
    signal longPressed()
    signal rightClicked()
    signal extraBack()
    signal extraForward()
    // enabled is Item.enabled: ancestor disable propagates.
    // visible does NOT propagate to children, so liveness walks
    // the ancestor chain (batch357 F3). batch1177: opacity is
    // part of liveness too -- a faded-out control is inert.
    signal clicked()
    property bool _live: true
    property bool _tabbable: true
    property bool _atFocusable: true
    property bool _visibleChain: true
    property bool _ancestorOpaque: true
    property bool _ready: false
    property var _liveWatched: []
    property var _heldKeys: []
    property bool _keyArmed: false
    property bool _suppressClick: false
    property int _pressedButton: 0
    property bool _everSelected: false
    property bool _tipSuppressed: false
    readonly property bool _keyHeld: root._keyArmed
        && root._heldKeys.length > 0
    readonly property bool _pressedVisual: root._live
        && ((area.pressed && area.containsMouse) || root._keyHeld)
    readonly property bool _focused: root.activeFocus && root._live
                                     && Theme.keyboardNavigation
    readonly property int _glyph: Math.max(0, Math.min(root.glyphSize,
                                                       root.width,
                                                       root.height))
    // batch1177 F8: trimmed naming, icon fallback, never blank.
    readonly property string _name: {
        var s = root.label.trim()
        if (s.length > 0) return s
        s = root.toolTip.trim()
        if (s.length > 0) return s
        return root.icon.replace(/[-_]+/g, " ").trim()
    }
    readonly property string _tipText: {
        var s = root.toolTip.trim()
        if (s.length === 0 && root.toolTip.length > 0)
            s = root.label.trim() // whitespace tip = accidental
        if (s.length === 0) return ""
        var suf = root.toolTipSuffix.trim()
        return suf.length > 0 ? s + "  " + suf : s
    }
    readonly property string _description: {
        var s = root.accessibleDescription.trim()
        return s === root._name ? "" : s
    }
    function _computeLive() {
        var visible = true, enabled = true, opaque = 1
        var it = root.parent
        while (it) {
            if (!it.visible) visible = false
            if (!it.enabled) enabled = false
            opaque *= it.opacity
            it = it.parent
        }
        root._visibleChain = visible && root.visible
        root._ancestorOpaque = opaque > 0.05
        var sizeOk = root.width >= 16 && root.height >= 16
        // Self-faded (hover-reveal) stays Tabbable: focus
        // arrival reveals it. Ancestor-faded never is.
        root._tabbable = root._visibleChain && enabled
            && root.enabled && root._ancestorOpaque
            && root.keyboardFocusable && sizeOk
        // Disabled-but-visible stays AT-focusable so its
        // reason is reachable; Tab still skips it.
        root._atFocusable = root._visibleChain
            && root._ancestorOpaque && root.keyboardFocusable
            && sizeOk
        return root._tabbable
            && (root.opacity > 0.05 || root.activeFocus)
    }
    function _refreshLive() { root._live = root._computeLive() }
    function _rewireLive() {
        for (var n = 0; n < root._liveWatched.length; n++) {
            root._liveWatched[n].visibleChanged
                .disconnect(root._refreshLive)
            root._liveWatched[n].enabledChanged
                .disconnect(root._refreshLive)
            root._liveWatched[n].opacityChanged
                .disconnect(root._refreshLive)
        }
        root._liveWatched = []
        var it = root
        while (it) {
            it.visibleChanged.connect(root._refreshLive)
            it.enabledChanged.connect(root._refreshLive)
            it.opacityChanged.connect(root._refreshLive)
            root._liveWatched.push(it)
            it = it.parent
        }
        root._refreshLive()
    }
    function _activate() {
        if (!root._live) return
        // Any activation ends a held-key gesture: hold Space,
        // click, release Space must fire once, not twice.
        root._heldKeys = []; root._keyArmed = false
        // mac help tag dismisses on click; it must not flip its
        // text under a stationary cursor (batch357 F6).
        if (area.containsMouse && !root.tipReshowOnActivate)
            root._tipSuppressed = true
        else if (root.tipReshowOnActivate)
            root._tipSuppressed = false
        root.clicked()
    }
    // batch1177 F6: focus candidates must be live through
    // their whole ancestor chain and inside this toolbar
    // row (Left/Right/Home/End/type-ahead) or column
    // (Up/Down): shared ancestor within 4 levels + same band.
    function _candidateOk(n, horizontal) {
        if (!n || n === root || !n.activeFocusOnTab) return false
        if (!n.visible || !n.enabled
                || n.width < 16 || n.height < 16) return false
        var opaque = 1, it = n.parent, shared = false
        var mine = []
        var m = root.parent
        while (m && mine.length < 4) { mine.push(m); m = m.parent }
        while (it) {
            if (!it.visible || !it.enabled) return false
            opaque *= it.opacity
            if (mine.indexOf(it) >= 0) shared = true
            it = it.parent
        }
        if (!shared || opaque <= 0.05) return false
        var a = root.mapToItem(null, root.width / 2, root.height / 2)
        var b = n.mapToItem(null, n.width / 2, n.height / 2)
        if (horizontal)
            return Math.abs(b.y - a.y)
                <= Math.max(root.height, n.height, 32)
        return Math.abs(b.x - a.x)
            <= Math.max(root.width, n.width, 40)
    }
    function _moveFocus(dir, horizontal) {
        var rtl = LayoutMirroring.enabled
        var a = root.mapToItem(null, root.width / 2, root.height / 2)
        var n = root.nextItemInFocusChain(dir > 0)
        var guard = 0
        while (n && n !== root && guard++ < 2000) {
            var b = n.mapToItem(null, n.width / 2, n.height / 2)
            var ahead = horizontal
                ? (dir > 0) !== rtl ? b.x > a.x + 1 : b.x < a.x - 1
                : dir > 0 ? b.y > a.y + 1 : b.y < a.y - 1
            if (ahead && root._candidateOk(n, horizontal)) {
                n.forceActiveFocus()
                return true
            }
            n = n.nextItemInFocusChain(dir > 0)
        }
        return false
    }
    function _edgeFocus(dir) {
        // Home/End = geometric first/last in the row (RTL
        // flips), never chain wrap into another surface.
        var rtl = LayoutMirroring.enabled
        var wantMax = (dir > 0) !== rtl
        var best = null, bestX = 0
        var n = root.nextItemInFocusChain(true), guard = 0
        while (n && n !== root && guard++ < 2000) {
            if (root._candidateOk(n, true)) {
                var x = n.mapToItem(null, n.width / 2, 0).x
                if (!best || (wantMax ? x > bestX : x < bestX)) {
                    best = n; bestX = x } }
            n = n.nextItemInFocusChain(true)
        }
        var mine = root.mapToItem(null, root.width / 2, 0).x
        if (best && (wantMax ? bestX > mine : bestX < mine)) {
            best.forceActiveFocus(); return true }
        return false
    }
    function _typeAhead(ch) {
        var n = root.nextItemInFocusChain(true), guard = 0
        while (n && n !== root && guard++ < 2000) {
            if (root._candidateOk(n, true)) {
                var s = (n.label !== undefined ? String(n.label)
                         : n.toolTip !== undefined
                           ? String(n.toolTip) : "").trim()
                if (s.length > 0
                        && s.charAt(0).toLowerCase() === ch) {
                    n.forceActiveFocus()
                    return true
                }
            }
            n = n.nextItemInFocusChain(true)
        }
        return false
    }
    on_LiveChanged: {
        if (root._ready && !root._live) {
            root._heldKeys = []; root._keyArmed = false
            if (root.activeFocus) {
                var fb = root.focusFallback
                if (fb && fb.visible && fb.enabled)
                    fb.forceActiveFocus()
                else if (!root._moveFocus(1, true)
                         && !root._moveFocus(-1, true))
                    root.focus = false
            }
        }
    }
    onSelectedChanged: if (root.selected) root._everSelected = true
    onParentChanged: if (root._ready) root._rewireLive()
    onKeyboardFocusableChanged: if (root._ready) root._refreshLive()
    onWidthChanged: if (root._ready) root._refreshLive()
    onHeightChanged: if (root._ready) root._refreshLive()
    Component.onCompleted: {
        root._everSelected = root.selected
        root._rewireLive(); root._ready = true
        if (!root._live && root.activeFocus) root.focus = false
        if (root.label.trim().length === 0
                && root.toolTip.trim().length === 0)
            console.warn("GlassIconButton: no label/toolTip, "
                         + "AT name falls back to icon '"
                         + root.icon + "'")
    }
    Component.onDestruction: {
        for (var n = 0; n < root._liveWatched.length; n++) {
            root._liveWatched[n].visibleChanged
                .disconnect(root._refreshLive)
            root._liveWatched[n].enabledChanged
                .disconnect(root._refreshLive)
            root._liveWatched[n].opacityChanged
                .disconnect(root._refreshLive)
        }
    }
    implicitWidth: Theme.iconButtonW; implicitHeight: Theme.iconButtonH
    Layout.minimumWidth: 22; Layout.minimumHeight: 20
    radius: height / 2 // true pill (28 high -> r14, video header)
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
    // batch1177: pressed wins over selected (press feedback
    // survives Reduce Motion), hover is the glassAlpha capsule
    // token so Clear stays truly clear and Tinted firms up.
    color: !root.enabled ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root._pressedVisual ? Theme.sidebarSelectionHover
         : root.selected ? (Theme.dark ? Theme.segmentedPill
                                       : Theme.sidebarSelection)
         : (area.containsMouse && root._live ? Theme.capsule : "transparent")
    border.color: root._live && (root.selected || root._pressedVisual
                  || area.containsMouse) ? Theme.hairline : "transparent"
    border.width: border.color.a > 0 ? 1 : 0
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    // Focus ring on Theme tokens, outside the fill like mac
    // (was a hardcoded 2px border eating the hover fill).
    Rectangle { objectName: "focusRing"; z: 2
        anchors.fill: parent
        anchors.margins: -Theme.focusRingOffset
        radius: height / 2; color: "transparent"
        border.color: Theme.focusRing
        border.width: Theme.focusRingWidth
        visible: root._focused }
    activeFocusOnTab: root._tabbable
    onActiveFocusChanged: {
        if (root.activeFocus) Theme.noteFocusArrival()
        else { root._heldKeys = []; root._keyArmed = false }
        if (root._ready) root._refreshLive()
    }
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!root._live) return
        if (event.key === Qt.Key_Escape) {
            // Held key: cancel it. Otherwise Esc leaves the
            // toolbar (focus back to content, batch357 F7).
            if (root._heldKeys.length > 0) root._keyArmed = false
            else if (root.escapeFocusNext) {
                root._moveFocus(1, true)
                if (root.activeFocus) root.focus = false
            } else root.focus = false
            event.accepted = true
        } else if (event.key === Qt.Key_Home
                   || event.key === Qt.Key_End) {
            root._edgeFocus(event.key === Qt.Key_Home ? -1 : 1)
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
                                 !== rtl ? 1 : -1, true)
            event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            root._moveFocus(1, false); event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            root._moveFocus(-1, false); event.accepted = true
        } else if (event.key === Qt.Key_Space
                   || event.key === Qt.Key_Return
                   || event.key === Qt.Key_Enter) {
            // Arm on down, fire once when the last held key
            // comes up; auto-repeat never re-arms or re-fires,
            // a Space+Return chord is one gesture, one fire.
            if (!event.isAutoRepeat
                    && root._heldKeys.indexOf(event.key) < 0) {
                if (root._heldKeys.length === 0)
                    root._keyArmed = true
                root._heldKeys = root._heldKeys.concat([event.key])
            }
            event.accepted = true
        } else if (event.text.length === 1
                   && (event.modifiers & ~Qt.ShiftModifier) === 0
                   && event.text.trim().length === 1) {
            // Type-ahead within the toolbar row (mac grammar);
            // duplicates cycle in chain order.
            root._typeAhead(event.text.toLowerCase())
            event.accepted = true
        }
    }
    Keys.onReleased: event => {
        var i = root._heldKeys.indexOf(event.key)
        if (i >= 0) {
            var rest = root._heldKeys.slice()
            rest.splice(i, 1)
            root._heldKeys = rest
            if (rest.length === 0 && root._keyArmed) {
                root._keyArmed = false
                if (!event.isAutoRepeat) root._activate()
            }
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
                           Theme.text.b, 0.9) }
    // Long-press progress hairline, only where opted in.
    Rectangle { z: 1; height: 2; radius: 1
        anchors.left: parent.left; anchors.leftMargin: 8
        anchors.bottom: parent.bottom; anchors.bottomMargin: 3
        color: Theme.text; opacity: 0.55
        width: 0; visible: root.longPressEnabled && area.pressed
                           && root._pressedButton === Qt.LeftButton
        Behavior on width { NumberAnimation { duration: 450 } }
        onVisibleChanged: width = visible
            ? Math.max(0, parent.width - 16) : 0 }
    MouseArea { id: area; anchors.fill: parent
                preventStealing: true
                // Hover stays alive while disabled-but-visible
                // so the help tag can name it + give the reason;
                // clicks are gated in onClicked, never fall
                // through from a visible button.
                hoverEnabled: root._visibleChain
                              && root._ancestorOpaque
                enabled: root._visibleChain && root._ancestorOpaque
                acceptedButtons: root.swallowSecondary
                    ? Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                      | Qt.BackButton | Qt.ForwardButton
                    : Qt.LeftButton | Qt.MiddleButton
                // Qt suppresses clicked after
                // pressAndHold: arm it only where a
                // consumer opted in, else slow clicks die.
                pressAndHoldInterval: root.longPressEnabled
                    ? 450 : 86400000
                cursorShape: Qt.ArrowCursor
                onExited: root._tipSuppressed = false
                onWheel: wheel => { if (root.swallowWheel
                                        || root.swallowSecondary)
                                        wheel.accepted = true }
                onPressed: mouse => {
                    root._pressedButton = mouse.button
                    root._suppressClick = false }
                onReleased: root._pressedButton = 0
                onCanceled: { root._pressedButton = 0
                              root._suppressClick = false }
                onPressAndHold: {
                    if (root.longPressEnabled && root._live
                            && root._pressedButton === Qt.LeftButton) {
                        root._suppressClick = true
                        root.longPressed() } }
                onClicked: mouse => {
                    if (!root._live) return
                    if (mouse.button === Qt.RightButton) {
                        root.rightClicked(); return }
                    if (mouse.button === Qt.BackButton) {
                        root.extraBack(); return }
                    if (mouse.button === Qt.ForwardButton) {
                        root.extraForward(); return }
                    if (mouse.button !== Qt.LeftButton) return
                    if (root._suppressClick) {
                        root._suppressClick = false; return }
                    Theme.noteMouseFocus()
                    if (root.mouseStealsFocus
                            && root.keyboardFocusable
                            && !root.activeFocus)
                        root.forceActiveFocus()
                    root._activate() } }
    // Icon-only controls name themselves on hover (label was
    // Accessible-only before: 130 toolbar buttons, no tooltip).
    // Disabled-but-visible still shows name + reason (mac help
    // tag); an invisible (faded) button never shows one.
    GlassTooltip { anchorPressed: area.pressed; text: !root.enabled
                         ? (root._description.length > 0
                            ? root._name + " — " + root._description
                            : root._name)
                         : root._tipText
                   shown: area.containsMouse && !root._tipSuppressed
                          && root._visibleChain
                          && root._ancestorOpaque
                          && (root.opacity > 0.05 || root.activeFocus)
                          && text.length > 0
                   above: root.toolTipAbove }
    Accessible.role: Accessible.Button
    Accessible.name: root._name
    Accessible.description: root._description
    Accessible.checkable: root._everSelected
    Accessible.checked: root.selected
    Accessible.focusable: root._atFocusable
    Accessible.ignored: !root._visibleChain
                        || !root._ancestorOpaque
    Accessible.onPressAction: {
        // keyboardFocusable:false opts out of AT press too,
        // not just Tab (batch1177 F7).
        if (root.keyboardFocusable) root._activate() }
}
