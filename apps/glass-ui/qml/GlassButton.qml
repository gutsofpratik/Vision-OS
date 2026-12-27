import QtQuick
import QtQuick.Window
// Glass button: blue primary, red danger, translucent secondary.
// Disabled (mac grammar): prominent fills desaturate to grey and the
// label drops to Theme.disabledText — never a blanket opacity fade,
// which washed the label to ~2:1 against the window body.
// Keyboard-focusable (Tab) with neutral focus ring; Space/Return activate.
// Press feedback is a 0.99 scale (80ms) + instant slight dim, interruptible
// (Behavior retargets mid-flight); Reduce Motion removes the scale.
// batch1097 (Testing1094 F1-F10): `enabled` is SHADOWED, not
// Item.enabled — with the real one, disabling the button also
// disabled its MouseArea, so clicks/wheel fell through to the row
// or list behind it; macOS disabled buttons swallow the click.
// The shadow keeps the area live to swallow left/right/middle/
// wheel while _live (own + ancestor enabled/visible walk, same
// pattern as GlassIconButton) gates activation, focus and AT.
// Ancestor disable still kills input at the ancestor (Qt), but
// _live then reads false so nothing here can fire.
// Original component, no Apple/Microsoft assets.
Rectangle {
    id: root
    property string label: ""
    // AT name override when the visible label repeats per row
    // or alone is ambiguous (batch447/772/1027 F9); empty
    // falls back to label in Accessible.name below.
    property string accessibleName: ""
    property color labelColor: "transparent" // override (destructive red text)
    property bool primary: false
    property bool danger: false
    property bool small: false // round1 sheet-footer pill (24px)
    property bool enabled: true // shadow, see header (F1)
    signal clicked()
    property bool _live: true
    property bool _enabledEff: true
    property bool _visibleEff: true
    property bool _ready: false
    property var _liveWatched: []
    property double _lastActivateMs: 0
    function _refreshLive() {
        var en = root.enabled, vis = root.visible, it = root.parent
        while (it) {
            if (!it.enabled) en = false
            if (!it.visible) vis = false
            it = it.parent
        }
        root._enabledEff = en; root._visibleEff = vis
        root._live = en && vis
    }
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
    // One commit path for mouse/Space/Return/AT (F2): a held
    // Space + Return, mouse-hold + Space, or a fast double-click
    // is ONE gesture, never two clicked() for destructive or
    // default actions. 250ms debounce covers double-click/AT spam.
    function _activate() {
        if (!root._live) return
        var now = Date.now()
        if (now - root._lastActivateMs < 250) return
        root._lastActivateMs = now
        root.clicked()
    }
    on_LiveChanged: {
        if (!root._live) {
            root._spaceHeld = false
            // Hidden focused button must leave the focus chain
            // (F3); disabled-but-visible keeps focus so its Keys
            // handler swallows Space/Return instead of firing
            // the dialog default behind it.
            if (root._ready && !root._visibleEff && root.activeFocus)
                root.focus = false
        }
    }
    onParentChanged: if (root._ready) root._rewireLive()
    Component.onCompleted: { root._rewireLive(); root._ready = true }
    Component.onDestruction: {
        for (var n = 0; n < root._liveWatched.length; n++) {
            root._liveWatched[n].visibleChanged
                .disconnect(root._refreshLive)
            root._liveWatched[n].enabledChanged
                .disconnect(root._refreshLive)
        }
    }
    readonly property bool _prominent: root.primary || root.danger
    // Live gate (batch447 F3): hidden/opacity-0 ancestor (sheet
    // faded out) must not stay clickable/keyable/AT-pressable or
    // keep focus. Binding walk captures ancestor visible/opacity.
    readonly property bool _live: {
        if (!root.enabled || root.inert || !root.visible
                || root.opacity <= 0)
            return false
        for (var n = root.parent; n; n = n.parent) {
            if (n.visible === false || n.opacity === 0
                    || n.enabled === false) return false
        }
        return true
    }
    on_LiveChanged: if (!root._live) {
                        root._spaceHeld = false
                        if (root.activeFocus) root.focus = false
                    }
    readonly property bool _windowActive: !Window.window
                                          || Window.window.active
    readonly property bool _hover: root._live && root._windowActive
                                   && area.containsMouse
    readonly property bool _focused: root.activeFocus && root._live
                                     && Theme.keyboardNavigation
    // mac press grammar: drag off a held button un-highlights it
    // (release outside already cancels); Space highlights on
    // key-down and fires on key-up, Esc/focus-loss cancels.
    property bool _spaceHeld: false
    readonly property bool _pressed: root._live
        && ((area.pressed && area.containsMouse) || root._spaceHeld)
    // Long labels cap instead of pushing siblings off-window (F6);
    // fixed-width callers elide and the tooltip recovers full text.
    implicitWidth: Math.min(labelText.implicitWidth, 320)
                   + (root.small ? 24 : 30)
    implicitHeight: root.small ? Theme.buttonHSmall : Theme.buttonH
    radius: Math.min(Theme.radiusButton, root.height / 2)
    opacity: 1 // press = darken below, not fade+shrink (mac grammar)
    scale: root._pressed && !Theme.reduceMotion ? Theme.pressScale : 1
    color: !root._enabledEff ? (root._prominent ? Theme.disabledFill
                                                : Theme.disabledCapsule)
         : !root._windowActive && root._prominent ? Theme.disabledFill
         : root.danger ? (root._pressed ? Qt.darker(Theme.danger, 1.18)
                          : root._hover ? Qt.lighter(Theme.danger, 1.12)
                          : Theme.danger)
         : root.primary ? (root._pressed ? Qt.darker(Theme.appAccentFill, 1.18)
                          : root._hover ? Qt.lighter(Theme.appAccentFill, 1.12)
                          : Theme.appAccentFill)
         : root._pressed ? Theme.sidebarSelectionHover
         : (root._hover ? Theme.buttonCapsuleHover : Theme.buttonCapsule)
    border.color: Theme.hairline
    border.width: 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    property bool keyboardFocusable: true // batch642 F3
    // Inert (batch1127): input/focus/AT dead like disabled, but
    // colours hold -- a dialog pill mid exit-fade or under a
    // stacked dialog must not snap to disabled grey.
    property bool inert: false
    activeFocusOnTab: root._live && root.keyboardFocusable
    // One key handler for Space/Return/Enter (was three).
    onActiveFocusChanged: {
        if (root.activeFocus) Theme.noteFocusArrival()
        else root._spaceHeld = false // focus loss cancels a held Space
    }
    Keys.onPressed: event => {
        if (!root._live) { // swallow, never reach dialog default (F3)
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Escape)
                event.accepted = true
            return
        }
        Theme.noteKeyboard()
        if (event.key === Qt.Key_Escape && root._spaceHeld) {
            root._spaceHeld = false; event.accepted = true; return
        }
        if (event.key === Qt.Key_Space) {
            // Mouse already held: same gesture, no second commit.
            if (!event.isAutoRepeat && !area.pressed)
                root._spaceHeld = true
            event.accepted = true
        } else if (event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            if (!event.isAutoRepeat) {
                root._spaceHeld = false // Return commits the gesture
                root._activate()
            }
            event.accepted = true
        }
    }
    Keys.onReleased: event => {
        if (event.key !== Qt.Key_Space || event.isAutoRepeat) return
        if (root._spaceHeld && root._live) root._activate()
        root._spaceHeld = false; event.accepted = true
    }
    // No pill shadow (Pratik Dec 24): rim/hairline only. Rims stay
    // on disabled buttons too (F10: they vanished in Clear), only
    // Reduce Transparency removes them; geometry clamps so narrow
    // or short buttons never get negative-width rims (F9).
    readonly property bool _rims: Theme.edgesOn
                                  && root.width >= 12 && root.height >= 6
    readonly property real _rimInset: Math.min(Theme.specularInset,
                                      Math.max(0, (root.width - 4) / 2))
    readonly property real _rimW: Math.max(0, root.width
                                           - root._rimInset * 2)
    Rectangle { // specular top rim, fades at corners via inset
                visible: root._rims
                x: root._rimInset; y: 1
                width: root._rimW
                height: 1; radius: 0.5; color: Theme.specular }
    Rectangle { // bottom rim shade
                visible: root._rims
                x: root._rimInset; y: root.height - 2
                width: root._rimW
                height: 1; radius: 0.5; color: Theme.rimBottom }
    Text { id: labelText; anchors.centerIn: parent
           // User data reaches label (bookmark titles): literal
           // text only, never markup (F4). Newlines flatten (F6).
           text: root.label.replace(/\s*\n\s*/g, " ")
           textFormat: Text.PlainText
           maximumLineCount: 1; wrapMode: Text.NoWrap
           width: Math.max(0, Math.min(implicitWidth, root.width - 16))
           elide: LayoutMirroring.enabled ? Text.ElideLeft
                                           : Text.ElideRight
           horizontalAlignment: Text.AlignHCenter
           // Disabled/inactive wins over labelColor, danger ink
           // wins over primary ink on the danger fill (F5).
           color: !root._enabledEff ? Theme.disabledText
                : !root._windowActive && root._prominent
                      ? Theme.disabledText
                : root.labelColor.a > 0 ? root.labelColor
                : root.danger ? "white"
                : root.primary ? Theme.appAccentInk : Theme.text
           font.family: Theme.font
           font.pixelSize: root.small ? Theme.callout : Theme.fontSize
           font.weight: Font.DemiBold }
    // Focus ring outside the pill at Theme offset/width (F10);
    // neutral, contrasts with the fill it surrounds.
    Rectangle { anchors.fill: parent
                anchors.margins: -Theme.focusRingOffset
                radius: root.radius + Theme.focusRingOffset
                color: "transparent"; z: 10
                visible: root._focused
                border.width: Math.max(2, Theme.focusRingWidth + 1)
                border.color: root._prominent
                    ? (Theme.dark ? "white" : "#1c1c20")
                    : Theme.focusRing }
    MouseArea { id: area; anchors.fill: parent
                // No preventStealing (F8): a drag starting on a
                // button inside a Flickable must scroll the list;
                // the steal cancels the press like macOS.
                hoverEnabled: true // track even disabled (F8:
                                   // enable-under-cursor shows hover)
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                 | Qt.MiddleButton
                // Inverse of the press scale so the hit area does
                // not shrink mid-press and slip edge presses (F8).
                scale: 1 / root.scale
                transformOrigin: Item.Center
                cursorShape: Qt.ArrowCursor // mac: buttons keep the arrow
                onPressed: mouse => mouse.accepted = true
                onWheel: wheel => wheel.accepted = true
                onClicked: mouse => {
                    if (mouse.button !== Qt.LeftButton || !root._live
                            || root._spaceHeld) return
                    Theme.noteMouseFocus()
                    if (!root.activeFocus && root.label.length > 0)
                        root.forceActiveFocus()
                    root._activate()
                } }
    GlassTooltip { text: root.label
                   shown: area.containsMouse && labelText.truncated
                          && root._live }
    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName.length > 0
                     ? root.accessibleName
                     : root.label.length > 0 ? root.label
                                             : qsTr("Button")
    Accessible.ignored: !root._live
    Accessible.focusable: root._live && root.label.length > 0
    Accessible.description: {
        var parts = []
        if (root.primary) parts.push(qsTr("Default button"))
        if (root.danger) parts.push(qsTr("Destructive"))
        if (!root._enabledEff) parts.push(qsTr("Disabled"))
        return parts.join(", ")
    }
    Accessible.onPressAction: root._activate()
}
