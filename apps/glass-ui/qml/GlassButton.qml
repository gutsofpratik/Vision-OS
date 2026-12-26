import QtQuick
// Glass button: blue primary, red danger, translucent secondary.
// Disabled (mac grammar): prominent fills desaturate to grey and the
// label drops to Theme.disabledText — never a blanket opacity fade,
// which washed the label to ~2:1 against the window body.
// Keyboard-focusable (Tab) with neutral focus ring; Space/Return activate.
// Press feedback is a 0.97 scale (80ms) + instant slight dim, interruptible
// (Behavior retargets mid-flight); Reduce Motion removes the scale.
// Original component, no Apple/Microsoft assets.
Rectangle {
    id: root
    property string label: ""
    // AT name when the visible label repeats per row (batch1027 F9).
    property string accessibleName: label
    // AT name when the visible label alone is ambiguous
    // (e.g. one Remove per ACL principal, batch772).
    property string accessibleName: ""
    property string accessibleName: "" // AT override (batch447: "Apply Title")
    property color labelColor: "transparent" // override (destructive red text)
    property bool primary: false
    property bool danger: false
    property bool small: false // round1 sheet-footer pill (24px)
    // enabled is Item.enabled: ancestor disable propagates.
    signal clicked()
    // Shared gates: prominent/focused each fed three bindings.
    readonly property bool _prominent: root.primary || root.danger
    // Live gate (batch447 F3): hidden/opacity-0 ancestor (sheet
    // faded out) must not stay clickable/keyable/AT-pressable or
    // keep focus. Binding walk captures ancestor visible/opacity.
    readonly property bool _live: {
        if (!root.enabled || !root.visible || root.opacity <= 0)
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
    readonly property bool _focused: root.activeFocus && root._live
                                     && Theme.keyboardNavigation
    // mac press grammar: drag off a held button un-highlights it
    // (release outside already cancels); Space highlights on
    // key-down and fires on key-up, Esc/focus-loss cancels.
    property bool _spaceHeld: false
    readonly property bool _pressed: root._live
        && ((area.pressed && area.containsMouse) || root._spaceHeld)
    implicitWidth: text.implicitWidth + (root.small ? 24 : 30)
    implicitHeight: root.small ? Theme.buttonHSmall : Theme.buttonH
    radius: Theme.radiusButton
    opacity: 1 // press = darken below, not fade+shrink (mac grammar)
    scale: root._pressed && !Theme.reduceMotion ? Theme.pressScale : 1
    color: !root.enabled ? (root._prominent ? Theme.disabledFill
                                                           : Theme.disabledCapsule)
         : root.danger ? (root._pressed ? Qt.darker(Theme.danger, 1.18)
                          : area.containsMouse ? Qt.lighter(Theme.danger, 1.12)
                          : Theme.danger)
         : root.primary ? (root._pressed ? Qt.darker(Theme.appAccentFill, 1.18)
                          : area.containsMouse ? Qt.lighter(Theme.appAccentFill, 1.12)
                          : Theme.appAccentFill)
         : root._pressed ? Theme.sidebarSelectionHover
         : (area.containsMouse ? Theme.capsuleHover : Theme.capsule)
    // Ring contrasts with the fill it sits on: accent ring on an
    // accent button was invisible (dialog default button).
    border.color: root._focused
        ? (root._prominent ? (Theme.dark ? "white" : "#1c1c20")
                           : Theme.focusRing)
        : Theme.hairline
    border.width: root._focused ? 2 : 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root._live
    // One key handler for Space/Return/Enter (was three).
    onActiveFocusChanged: {
        if (root.activeFocus) Theme.noteFocusArrival()
        else root._spaceHeld = false // focus loss cancels a held Space
    }
    onEnabledChanged: if (!root.enabled) root._spaceHeld = false
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!root._live) return
        if (event.key === Qt.Key_Escape && root._spaceHeld) {
            root._spaceHeld = false; event.accepted = true; return
        }
        if (event.key === Qt.Key_Space) {
            if (!event.isAutoRepeat) root._spaceHeld = true
            event.accepted = true
        } else if (event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            if (!event.isAutoRepeat) root.clicked()
            event.accepted = true
        }
    }
    Keys.onReleased: event => {
        if (event.key !== Qt.Key_Space || event.isAutoRepeat) return
        if (root._spaceHeld && root._live) root.clicked()
        root._spaceHeld = false; event.accepted = true
    }
    // No pill shadow (Pratik Dec 24): rim/hairline only.
    // Rim pair exists only when it can show (enabled + transparency
    // on); disabled / Reduce Transparency buttons carry neither rect.
    // Rim pair as direct rects (was Loader+Item+2 rects per button).
    readonly property bool _rims: root.enabled && Theme.edgesOn
    // Rim width shared: both strips recomputed it per resize.
    readonly property real _rimW: root.width - Theme.specularInset * 2
    // Rim geometry as x/width bindings: four anchor lines per rim
    // re-evaluated on every button resize for the same inset math.
    Rectangle { // specular top rim, fades at corners via inset
                visible: root._rims
                x: Theme.specularInset; y: 1
                width: root._rimW
                height: 1; radius: 0.5; color: Theme.specular }
    Rectangle { // bottom rim shade
                visible: root._rims
                x: Theme.specularInset; y: root.height - 2
                width: root._rimW
                height: 1; radius: 0.5; color: Theme.rimBottom }
    Text { textFormat: Text.PlainText; id: text; anchors.centerIn: parent; text: root.label
           width: Math.max(0, Math.min(implicitWidth, root.width - 16))
           elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
           color: root.labelColor.a > 0 ? root.labelColor
                : !root.enabled ? Theme.disabledText
                : root.primary ? Theme.appAccentInk
                : root.danger ? "white" : Theme.text
           font.family: Theme.font
           font.pixelSize: root.small ? Theme.callout : Theme.fontSize
           font.weight: Font.DemiBold }
    MouseArea { id: area; anchors.fill: parent
                preventStealing: true
                hoverEnabled: root._live // no hover delivery while disabled
                enabled: root._live
                cursorShape: Qt.ArrowCursor // mac: buttons keep the arrow
                onClicked: { Theme.noteMouseFocus()
                             if (!root.activeFocus) root.forceActiveFocus()
                             root.clicked() } }
    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName.length > 0
                     ? root.accessibleName : root.label
    Accessible.ignored: !root._live
    Accessible.onPressAction: if (root._live) root.clicked()
}
